#pragma once

#include <string_view>

namespace arcane::agent {

// Collapses the act-transition loading screen to nothing while a raid is in
// play, so joining and leaving a raid does not sit on the artwork.
[[nodiscard]] bool install_raid_loading_skip_hook() noexcept;

// Called from the packet bridge for every received packet.
void observe_raid_loading_packet(std::string_view packet) noexcept;

void reset_raid_loading_skip() noexcept;

} // namespace arcane::agent
