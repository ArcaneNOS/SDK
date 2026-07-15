#pragma once

namespace arcane::agent {

// Installs the exact fairy setup and effect-render hooks as one transaction.
// Both hooks remain stock-only until the authenticated host enables the feature
// and the four required client archive entries have been verified locally.
[[nodiscard]] bool install_dragon_fairy_hooks() noexcept;

} // namespace arcane::agent
