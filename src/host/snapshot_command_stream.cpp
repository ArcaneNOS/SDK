#include "snapshot_command_stream.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>

#include <arcane/snapshot/wire.hpp>

namespace arcane::host {
namespace {

template <typename WireEntry, typename SourceEntry, typename Convert>
[[nodiscard]] bool send_snapshot(
    pipe_server& pipe,
    std::uint64_t& sequence,
    ipc::feature_id feature,
    std::uint64_t revision,
    std::span<const SourceEntry> entries,
    Convert convert) noexcept {
    if (revision == 0 || entries.size() > snapshot::wire::maximum_entries ||
        entries.size() > std::numeric_limits<std::uint16_t>::max()) {
        return false;
    }

    constexpr std::size_t entries_per_batch =
        (ipc::max_payload_size - sizeof(snapshot::wire::batch_header)) / sizeof(WireEntry);
    static_assert(entries_per_batch != 0);

    const auto total = static_cast<std::uint16_t>(entries.size());
    std::size_t offset = 0;
    do {
        const std::size_t remaining = entries.size() - offset;
        const std::size_t count = std::min(remaining, entries_per_batch);

        snapshot::wire::batch_header header{};
        header.revision = revision;
        header.offset = static_cast<std::uint16_t>(offset);
        header.entry_count = static_cast<std::uint16_t>(count);
        header.total_count = total;
        header.flags = static_cast<std::uint16_t>(
            (offset == 0 ? snapshot::wire::batch_begin : 0U) |
            (offset + count == entries.size() ? snapshot::wire::batch_end : 0U));

        ipc::command_payload command{};
        command.type = ipc::command_type::publish_snapshot;
        command.feature = feature;
        std::memcpy(command.data.data(), &header, sizeof(header));

        std::size_t cursor = sizeof(header);
        for (std::size_t index = 0; index < count; ++index) {
            const WireEntry value = convert(entries[offset + index]);
            std::memcpy(command.data.data() + cursor, &value, sizeof(value));
            cursor += sizeof(value);
        }
        command.data_size = static_cast<std::uint32_t>(cursor);
        if (pipe.send(ipc::message_type::command, sequence++, command) !=
            ipc::io_result::success) {
            return false;
        }
        offset += count;
    } while (offset < entries.size());
    return true;
}

} // namespace

bool send_target_block_snapshot(
    pipe_server& pipe,
    std::uint64_t& sequence,
    std::uint64_t revision,
    std::span<const target_block> entries) noexcept {
    return send_snapshot<snapshot::wire::target_block_entry>(
        pipe, sequence, ipc::feature_id::space_target_block, revision, entries,
        [](const target_block& value) noexcept {
            return snapshot::wire::target_block_entry{value.visual_type, value.entity_id};
        });
}

bool send_guard_talk_snapshot(
    pipe_server& pipe,
    std::uint64_t& sequence,
    std::uint64_t revision,
    std::span<const std::int32_t> entries) noexcept {
    return send_snapshot<snapshot::wire::guard_talk_entry>(
        pipe, sequence, ipc::feature_id::guard_talk, revision, entries,
        [](std::int32_t entity_id) noexcept {
            return snapshot::wire::guard_talk_entry{entity_id};
        });
}

bool send_rank_icon_snapshot(
    pipe_server& pipe,
    std::uint64_t& sequence,
    std::uint64_t revision,
    std::span<const rank_icon> entries) noexcept {
    return send_snapshot<snapshot::wire::rank_icon_entry>(
        pipe, sequence, ipc::feature_id::role_rank_icons, revision, entries,
        [](const rank_icon& value) noexcept {
            return snapshot::wire::rank_icon_entry{value.character_id, value.image_id};
        });
}

} // namespace arcane::host
