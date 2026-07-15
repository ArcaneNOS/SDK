#pragma once

#include <Windows.h>

namespace arcane::agent {

// Captures the live specialist-information form after the stock refresh call.
// Selector widgets remain owned by the stock parent; the SDK keeps only
// validated non-owning leases through native_ui_renderer.
[[nodiscard]] bool install_specialist_build_selector_hook() noexcept;

} // namespace arcane::agent
