#pragma once

#include <cstdint>

#include <arcane/ipc/protocol.hpp>

namespace arcane::agent {

// Applies one bounded host snapshot batch. A state becomes visible only after the final
// batch has been validated; hooks never observe partially received IPC data.
[[nodiscard]] bool apply_snapshot_command(const ipc::command_payload& command) noexcept;
void reset_state_snapshots() noexcept;

// Lock-free, allocation-free hook queries. A racing update fails open after bounded retries.
[[nodiscard]] bool is_target_entity_blocked(
    std::int32_t visual_type,
    std::int32_t entity_id) noexcept;
[[nodiscard]] bool is_guard_talkable(std::int32_t entity_id) noexcept;
[[nodiscard]] std::uint16_t rank_icon_for(std::int32_t character_id) noexcept;

} // namespace arcane::agent
