#pragma once

namespace arcane::agent {

// Collapses the act-transition loading screen to nothing, so a map change never
// sits on the artwork.
//
// This used to fire only while a raid packet had arrived in the previous thirty
// seconds. A team that forms and then waits before pressing start does not meet
// that, which is when players kept reporting the screen coming back, so the
// scoping is gone and the scene is collapsed on every transition. Act intro
// slideshows no longer play as a result - a deliberate trade.
[[nodiscard]] bool install_raid_loading_skip_hook() noexcept;

} // namespace arcane::agent
