#include "state_snapshot.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstring>

#include <arcane/snapshot/wire.hpp>

namespace arcane::agent {
namespace {

template <typename Entry>
struct staged_snapshot final {
    std::array<Entry, snapshot::wire::maximum_entries> entries{};
    std::size_t count = 0;
    std::size_t total = 0;
    std::uint64_t revision = 0;
    std::uint64_t committed_revision = 0;
    bool active = false;
};

struct target_atomic_snapshot final {
    std::atomic<std::uint32_t> sequence{0};
    std::atomic<std::uint32_t> count{0};
    std::array<std::atomic<std::int32_t>, snapshot::wire::maximum_entries> visual_types{};
    std::array<std::atomic<std::int32_t>, snapshot::wire::maximum_entries> entity_ids{};
};

struct guard_atomic_snapshot final {
    std::atomic<std::uint32_t> sequence{0};
    std::atomic<std::uint32_t> count{0};
    std::array<std::atomic<std::int32_t>, snapshot::wire::maximum_entries> entity_ids{};
};

struct rank_atomic_snapshot final {
    std::atomic<std::uint32_t> sequence{0};
    std::atomic<std::uint32_t> count{0};
    std::array<std::atomic<std::int32_t>, snapshot::wire::maximum_entries> character_ids{};
    std::array<std::atomic<std::uint16_t>, snapshot::wire::maximum_entries> image_ids{};
};

staged_snapshot<snapshot::wire::target_block_entry> staged_targets;
staged_snapshot<snapshot::wire::guard_talk_entry> staged_guards;
staged_snapshot<snapshot::wire::rank_icon_entry> staged_ranks;
target_atomic_snapshot targets;
guard_atomic_snapshot guards;
rank_atomic_snapshot ranks;

template <typename Snapshot, typename Write>
void commit_atomic(Snapshot& destination, std::size_t count, Write write) noexcept {
    destination.sequence.fetch_add(1, std::memory_order_acq_rel);
    for (std::size_t index = 0; index < count; ++index) {
        write(index);
    }
    destination.count.store(static_cast<std::uint32_t>(count), std::memory_order_relaxed);
    destination.sequence.fetch_add(1, std::memory_order_release);
}

void commit_targets(
    const std::array<snapshot::wire::target_block_entry, snapshot::wire::maximum_entries>& values,
    std::size_t count) noexcept {
    commit_atomic(targets, count, [&values](std::size_t index) noexcept {
        targets.visual_types[index].store(values[index].visual_type, std::memory_order_relaxed);
        targets.entity_ids[index].store(values[index].entity_id, std::memory_order_relaxed);
    });
}

void commit_guards(
    const std::array<snapshot::wire::guard_talk_entry, snapshot::wire::maximum_entries>& values,
    std::size_t count) noexcept {
    commit_atomic(guards, count, [&values](std::size_t index) noexcept {
        guards.entity_ids[index].store(values[index].entity_id, std::memory_order_relaxed);
    });
}

void commit_ranks(
    const std::array<snapshot::wire::rank_icon_entry, snapshot::wire::maximum_entries>& values,
    std::size_t count) noexcept {
    commit_atomic(ranks, count, [&values](std::size_t index) noexcept {
        ranks.character_ids[index].store(values[index].character_id, std::memory_order_relaxed);
        ranks.image_ids[index].store(values[index].image_id, std::memory_order_relaxed);
    });
}

template <typename Entry, typename Validate, typename Commit>
[[nodiscard]] bool apply_batch(
    const ipc::command_payload& command,
    staged_snapshot<Entry>& staging,
    Validate validate,
    Commit commit) noexcept {
    if (command.data_size < sizeof(snapshot::wire::batch_header) ||
        command.data_size > command.data.size()) {
        staging.active = false;
        return false;
    }

    snapshot::wire::batch_header header{};
    std::memcpy(&header, command.data.data(), sizeof(header));
    const std::size_t expected_size = sizeof(header) +
        static_cast<std::size_t>(header.entry_count) * sizeof(Entry);
    const bool begin = (header.flags & snapshot::wire::batch_begin) != 0;
    const bool end = (header.flags & snapshot::wire::batch_end) != 0;
    if ((header.flags & ~(snapshot::wire::batch_begin | snapshot::wire::batch_end)) != 0 ||
        header.revision == 0 || header.total_count > snapshot::wire::maximum_entries ||
        header.entry_count > header.total_count || expected_size != command.data_size ||
        static_cast<std::size_t>(header.offset) + header.entry_count > header.total_count) {
        staging.active = false;
        return false;
    }

    if (begin) {
        if (header.offset != 0 || header.revision <= staging.committed_revision) {
            staging.active = false;
            return false;
        }
        staging.count = 0;
        staging.total = header.total_count;
        staging.revision = header.revision;
        staging.active = true;
    }
    if (!staging.active || staging.revision != header.revision ||
        staging.total != header.total_count || staging.count != header.offset) {
        staging.active = false;
        return false;
    }

    const std::byte* cursor = command.data.data() + sizeof(header);
    for (std::size_t index = 0; index < header.entry_count; ++index) {
        Entry value{};
        std::memcpy(&value, cursor + index * sizeof(Entry), sizeof(value));
        if (!validate(value)) {
            staging.active = false;
            return false;
        }
        staging.entries[staging.count++] = value;
    }

    if (!end) {
        return staging.count < staging.total;
    }
    if (staging.count != staging.total) {
        staging.active = false;
        return false;
    }

    commit(staging.entries, staging.count);
    staging.committed_revision = staging.revision;
    staging.active = false;
    return true;
}

template <typename Snapshot, typename Query>
[[nodiscard]] auto query_atomic(const Snapshot& source, Query query) noexcept
    -> decltype(query(std::size_t{})) {
    using result_type = decltype(query(std::size_t{}));
    for (std::size_t attempt = 0; attempt < 3; ++attempt) {
        const std::uint32_t before = source.sequence.load(std::memory_order_acquire);
        if ((before & 1U) != 0) {
            continue;
        }
        const std::size_t count = source.count.load(std::memory_order_relaxed);
        result_type result{};
        for (std::size_t index = 0; index < count; ++index) {
            result = query(index);
            if (result != result_type{}) {
                break;
            }
        }
        const std::uint32_t after = source.sequence.load(std::memory_order_acquire);
        if (before == after) {
            return result;
        }
    }
    return result_type{};
}

} // namespace

bool apply_snapshot_command(const ipc::command_payload& command) noexcept {
    if (command.type != ipc::command_type::publish_snapshot) {
        return false;
    }
    if (command.feature == ipc::feature_id::space_target_block) {
        return apply_batch(
            command, staged_targets,
            [](const snapshot::wire::target_block_entry& value) noexcept {
                return value.visual_type > 0 && value.entity_id > 0;
            },
            commit_targets);
    }
    if (command.feature == ipc::feature_id::guard_talk) {
        return apply_batch(
            command, staged_guards,
            [](const snapshot::wire::guard_talk_entry& value) noexcept {
                return value.entity_id > 0;
            },
            commit_guards);
    }
    if (command.feature == ipc::feature_id::role_rank_icons) {
        return apply_batch(
            command, staged_ranks,
            [](const snapshot::wire::rank_icon_entry& value) noexcept {
                return value.character_id > 0 && value.image_id != 0;
            },
            commit_ranks);
    }
    return false;
}

void reset_state_snapshots() noexcept {
    commit_targets(staged_targets.entries, 0);
    commit_guards(staged_guards.entries, 0);
    commit_ranks(staged_ranks.entries, 0);
    staged_targets = {};
    staged_guards = {};
    staged_ranks = {};
}

bool is_target_entity_blocked(std::int32_t visual_type, std::int32_t entity_id) noexcept {
    if (visual_type <= 0 || entity_id <= 0) {
        return false;
    }
    return query_atomic(targets, [entity_id](std::size_t index) noexcept {
        const std::int32_t candidate_id =
            targets.entity_ids[index].load(std::memory_order_relaxed);
        return candidate_id == entity_id;
    });
}

bool is_guard_talkable(std::int32_t entity_id) noexcept {
    if (entity_id <= 0) {
        return false;
    }
    return query_atomic(guards, [entity_id](std::size_t index) noexcept {
        return guards.entity_ids[index].load(std::memory_order_relaxed) == entity_id;
    });
}

std::uint16_t rank_icon_for(std::int32_t character_id) noexcept {
    if (character_id <= 0) {
        return 0;
    }
    return query_atomic(ranks, [character_id](std::size_t index) noexcept -> std::uint16_t {
        if (ranks.character_ids[index].load(std::memory_order_relaxed) != character_id) {
            return 0;
        }
        return ranks.image_ids[index].load(std::memory_order_relaxed);
    });
}

} // namespace arcane::agent
