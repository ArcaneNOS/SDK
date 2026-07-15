#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <span>

#include <arcane/snapshot/wire.hpp>

#include "state_snapshot.hpp"

namespace {

template <typename Entry>
arcane::ipc::command_payload command(
    arcane::ipc::feature_id feature,
    std::uint64_t revision,
    std::uint16_t offset,
    std::uint16_t total,
    std::uint16_t flags,
    std::span<const Entry> entries) {
    arcane::ipc::command_payload result{};
    result.type = arcane::ipc::command_type::publish_snapshot;
    result.feature = feature;

    arcane::snapshot::wire::batch_header header{};
    header.revision = revision;
    header.offset = offset;
    header.entry_count = static_cast<std::uint16_t>(entries.size());
    header.total_count = total;
    header.flags = flags;
    std::memcpy(result.data.data(), &header, sizeof(header));
    if (!entries.empty()) {
        std::memcpy(
            result.data.data() + sizeof(header), entries.data(), entries.size_bytes());
    }
    result.data_size = static_cast<std::uint32_t>(sizeof(header) + entries.size_bytes());
    return result;
}

} // namespace

int main() {
    using namespace arcane;
    agent::reset_state_snapshots();

    const std::array first_target{snapshot::wire::target_block_entry{3, 101}};
    auto first = command(
        ipc::feature_id::space_target_block, 1, 0, 2, snapshot::wire::batch_begin,
        std::span<const snapshot::wire::target_block_entry>(first_target));
    assert(agent::apply_snapshot_command(first));
    assert(!agent::is_target_entity_blocked(3, 101));

    const std::array second_target{snapshot::wire::target_block_entry{4, 202}};
    auto second = command(
        ipc::feature_id::space_target_block, 1, 1, 2, snapshot::wire::batch_end,
        std::span<const snapshot::wire::target_block_entry>(second_target));
    assert(agent::apply_snapshot_command(second));
    assert(agent::is_target_entity_blocked(3, 101));
    assert(agent::is_target_entity_blocked(2, 101));
    assert(agent::is_target_entity_blocked(4, 202));
    assert(!agent::is_target_entity_blocked(4, 999));

    auto stale = command<snapshot::wire::target_block_entry>(
        ipc::feature_id::space_target_block, 1, 0, 0,
        snapshot::wire::batch_begin | snapshot::wire::batch_end, {});
    assert(!agent::apply_snapshot_command(stale));
    assert(agent::is_target_entity_blocked(3, 101));

    const std::array guard_entries{snapshot::wire::guard_talk_entry{7001}};
    auto guard = command(
        ipc::feature_id::guard_talk, 1, 0, 1,
        snapshot::wire::batch_begin | snapshot::wire::batch_end,
        std::span<const snapshot::wire::guard_talk_entry>(guard_entries));
    assert(agent::apply_snapshot_command(guard));
    assert(agent::is_guard_talkable(7001));
    assert(!agent::is_guard_talkable(7002));

    const std::array rank_entries{snapshot::wire::rank_icon_entry{42, 40057}};
    auto rank = command(
        ipc::feature_id::role_rank_icons, 1, 0, 1,
        snapshot::wire::batch_begin | snapshot::wire::batch_end,
        std::span<const snapshot::wire::rank_icon_entry>(rank_entries));
    assert(agent::apply_snapshot_command(rank));
    assert(agent::rank_icon_for(42) == 40057);
    assert(agent::rank_icon_for(43) == 0);

    auto clear_guard = command<snapshot::wire::guard_talk_entry>(
        ipc::feature_id::guard_talk, 2, 0, 0,
        snapshot::wire::batch_begin | snapshot::wire::batch_end, {});
    assert(agent::apply_snapshot_command(clear_guard));
    assert(!agent::is_guard_talkable(7001));

    agent::reset_state_snapshots();
    assert(!agent::is_target_entity_blocked(3, 101));
    assert(agent::rank_icon_for(42) == 0);
    std::cout << "FOCUSED_STATE_SNAPSHOT=PASS\n";
    return 0;
}
