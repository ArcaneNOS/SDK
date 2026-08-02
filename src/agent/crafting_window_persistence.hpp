#pragma once

namespace arcane::agent {

// Stops an NPC's crafting list closing itself the moment you produce something.
//
// The stock produce action sends the production packet and then closes whatever
// window is open, so making a second item meant walking back into the NPC every
// time. Nothing on the wire asks for that close; it is the client's own doing.
[[nodiscard]] bool install_crafting_window_persistence() noexcept;

} // namespace arcane::agent
