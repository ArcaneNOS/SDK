#pragma once

namespace arcane::agent {

// Removes the four second full-screen artwork on entering and leaving the raid.
//
// The client keys that screen on the map change, not on any packet: a ten entry
// table of (from, to) map pairs, of which two are the raid's. Only those two are
// rewritten, so every other transition keeps its stock screen.
[[nodiscard]] bool install_raid_map_transition_screen_patch() noexcept;

} // namespace arcane::agent
