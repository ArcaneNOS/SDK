#pragma once

#include <cstdint>
#include <string_view>

namespace arcane::agent {

struct role_display_override final {
    std::uint32_t color = 0;
    std::wstring_view prefix;
};

[[nodiscard]] bool resolve_role_display(
    std::uint16_t raw_role,
    role_display_override& output) noexcept;

} // namespace arcane::agent
