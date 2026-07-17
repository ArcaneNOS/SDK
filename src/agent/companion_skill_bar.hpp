#pragma once

#include <cstdint>
#include <string_view>

namespace arcane::agent {

enum class companion_sync_failure_action : std::uint8_t {
    retry_during_settle,
    defer_to_maintenance,
};

[[nodiscard]] constexpr companion_sync_failure_action companion_sync_failure_policy(
    std::uint64_t now_ms,
    std::uint64_t settle_deadline_ms) noexcept {
    return settle_deadline_ms != 0 && now_ms < settle_deadline_ms
        ? companion_sync_failure_action::retry_during_settle
        : companion_sync_failure_action::defer_to_maintenance;
}

// Called from the packet probe. It only parses bounded packet text and updates
// atomics; all Delphi widget access stays on the stock UI thread.
void observe_companion_skill_bar_packet(std::string_view packet) noexcept;

// Called by the WH_GETMESSAGE dispatcher on the stock UI thread.
void sync_companion_skill_bar() noexcept;

void reset_companion_skill_bar() noexcept;

} // namespace arcane::agent
