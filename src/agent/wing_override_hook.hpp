#pragma once

#include <cstdint>

namespace arcane::agent {

[[nodiscard]] std::int32_t resolve_additional_wing(
    std::int32_t style,
    std::int32_t level) noexcept;
[[nodiscard]] bool install_wing_override_hook() noexcept;

} // namespace arcane::agent
