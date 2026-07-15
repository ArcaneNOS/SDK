#pragma once

#include <array>
#include <cstdint>

namespace arcane::contracts::crafting_sp {

// Arcane.exe 0.9.3.3252. At 0x006908A9 the stock combine-slot callback
// rejects equipment subtype >= 4. Changing JAE to JA admits only subtype 4;
// the surrounding inventory and required-VNUM checks remain stock.
inline constexpr std::uint32_t drop_gate_rva = 0x002908A9U;
inline constexpr std::array<std::byte, 6> stock_branch{
    std::byte{0x0F}, std::byte{0x83}, std::byte{0xD5},
    std::byte{0x00}, std::byte{0x00}, std::byte{0x00}};
inline constexpr std::array<std::byte, 6> sdk_branch{
    std::byte{0x0F}, std::byte{0x87}, std::byte{0xD5},
    std::byte{0x00}, std::byte{0x00}, std::byte{0x00}};

} // namespace arcane::contracts::crafting_sp
