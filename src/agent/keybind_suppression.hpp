#pragma once

namespace arcane::agent {

// Drops Shift+Enter before the client dispatches it.
//
// The stock client resizes the game window on Shift+Enter, which is easy to hit
// by accident while typing and interrupts play. Plain Enter is untouched, so
// chat keeps working.
[[nodiscard]] bool install_keybind_suppression_hook() noexcept;

} // namespace arcane::agent
