#pragma once

#include <array>
#include <cstdint>

namespace arcane::contracts::sp_perfection {

// Arcane.exe 0.9.3.3252. FUN_006be780 resolves perfection stones. The
// six-byte compare at 0x006BE8F4 is inside the stock card-accept routine and
// its accepted path begins exactly 0x80 bytes after the compare.
inline constexpr std::uint32_t stone_resolver_rva = 0x002BE780U;
inline constexpr std::uint32_t limited_card_gate_rva = 0x002BE8F4U;
inline constexpr std::uint32_t limited_card_accept_delta = 0x80U;
inline constexpr std::array<std::byte, 6> stone_resolver_entry{
    std::byte{0x81}, std::byte{0xFA}, std::byte{0x92},
    std::byte{0x03}, std::byte{0x00}, std::byte{0x00}};
inline constexpr std::array<std::byte, 6> limited_card_gate_entry{
    std::byte{0x81}, std::byte{0xFA}, std::byte{0x91},
    std::byte{0x11}, std::byte{0x00}, std::byte{0x00}};

} // namespace arcane::contracts::sp_perfection
