#pragma once

#include <string_view>

namespace arcane::agent {

// Called from the packet probe. It only parses bounded packet text and updates
// atomics; all Delphi widget access stays on the stock UI thread.
void observe_companion_skill_bar_packet(std::string_view packet) noexcept;

// Called by the WH_GETMESSAGE dispatcher on the stock UI thread.
void sync_companion_skill_bar() noexcept;

void reset_companion_skill_bar() noexcept;

} // namespace arcane::agent
