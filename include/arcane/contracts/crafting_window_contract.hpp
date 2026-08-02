#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::crafting_window {

// Arcane.exe 0.9.3.3252.
//
// FUN_00690c00 is the crafting window's produce action - the one behind the
// list an NPC opens, reached because a recipe list arrives as "m_list 2" and
// the m_list handler at 0x00719FB4 routes anything that is not type 4 or 5 to
// this window. It formats the production packet (the function carries the
// "pdtse 0 " and "u_s " literals), sends it at 0x00691050, and then, at
// 0x0069105C, unconditionally calls 0x0072F718.
//
// 0x0072F718 ignores its argument: it reads the open-window global at
// 0x0078C224 and tears down whatever is currently up. So the window closed
// itself the instant the player pressed produce, and buying a second thing
// meant walking back into the NPC. Nothing on the wire asks for it - the
// server never sends shop_end on this path.
//
// Replacing the call with NOPs leaves the window standing. The counters
// 0x0072F718 decrements at [0x0078C484]+0xA8/+0xAC track how many windows are
// open, so skipping them is right precisely because no window closed.
inline constexpr std::uint32_t produce_close_call_rva = 0x0029105CU;

// call 0x0072F718 (0x0069105C + 5 + 0x0009E6B7)
inline constexpr std::array<std::byte, 5> stock_close_call{
    std::byte{0xE8}, std::byte{0xB7}, std::byte{0xE6},
    std::byte{0x09}, std::byte{0x00}};

inline constexpr std::array<std::byte, 5> sdk_keep_window_open{
    std::byte{0x90}, std::byte{0x90}, std::byte{0x90},
    std::byte{0x90}, std::byte{0x90}};

} // namespace arcane::contracts::crafting_window
