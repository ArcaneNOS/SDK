#include "role_display_catalog.hpp"

#include <array>

namespace arcane::agent {
namespace {

struct role_entry final {
    std::uint16_t role = 0;
    std::uint32_t color = 0;
    std::wstring_view prefix;
};

// V2 equivalents of the embedded config/RoleColorConfig.ini catalog.
constexpr std::array<role_entry, 3> entries{{
    role_entry{2, 0xFFC000FFU, L"[GM]"},
    role_entry{8, 0xFFFFA500U, L"[MOD]"},
    role_entry{10, 0xFFFF4040U, L"[ADM]"},
}};

} // namespace

bool resolve_role_display(
    std::uint16_t raw_role,
    role_display_override& output) noexcept {
    output = {};
    const std::array<std::uint16_t, 4> candidates{{
        raw_role,
        static_cast<std::uint16_t>(raw_role & ~0x0004U),
        static_cast<std::uint16_t>(raw_role & ~0x0001U),
        static_cast<std::uint16_t>(raw_role & ~0x0005U),
    }};
    for (std::uint16_t candidate : candidates) {
        for (const role_entry& entry : entries) {
            if (entry.role == candidate) {
                output.color = entry.color;
                output.prefix = entry.prefix;
                return true;
            }
        }
    }
    return false;
}

} // namespace arcane::agent
