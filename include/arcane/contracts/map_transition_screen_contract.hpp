#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::map_transition_screen {

// Arcane.exe 0.9.3.3252.
//
// The full-screen artwork on a raid entry is not a widget, an act scene or any
// frame the packet handlers raise - which is why none of those ever move while
// it is up. It is keyed on the map change itself.
//
// FUN_005AEA1C is the client's on-map-changed hook. It shifts the previous map
// into [this+0x28], stores the new one in [this+0x2C], then walks a ten entry
// table of (from, to) map pairs at 0x0078A8F8. On a match it clears [this+0x48]
// and calls 0x005AE984 with edx = 0xFA0, four seconds, which is the screen.
//
// The table as shipped:
//     [0] 155  -> 170      [5] 248  -> 247   <- raid exit
//     [1] 170  -> 145      [6] 2629 -> 2631
//     [2] 228  -> 1        [7] 2650 -> 2631
//     [3] 1    -> 228      [8] 2631 -> 170
//     [4] 247  -> 248      [9] 2631 -> 145
//         ^ raid entry
//
// Entries 4 and 5 are the pair the Fernon raid uses - confirmed off the wire,
// where starting the raid sends c_map 3 247 0 then c_map 3 248 1. Rewriting
// just those two to a map id that cannot occur leaves the other eight
// transitions showing their artwork exactly as stock.
inline constexpr std::uint32_t entry_4_rva = 0x0038A918U;   // 247 -> 248
inline constexpr std::uint32_t entry_5_rva = 0x0038A920U;   // 248 -> 247

inline constexpr std::array<std::byte, 8> stock_entry_4{
    std::byte{0xF7}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
    std::byte{0xF8}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00}};

inline constexpr std::array<std::byte, 8> stock_entry_5{
    std::byte{0xF8}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
    std::byte{0xF7}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00}};

// -1 for both halves: the walk compares against the live map id, which is never
// negative, so the pair simply never matches and the call is never reached.
inline constexpr std::array<std::byte, 8> sdk_never_matches{
    std::byte{0xFF}, std::byte{0xFF}, std::byte{0xFF}, std::byte{0xFF},
    std::byte{0xFF}, std::byte{0xFF}, std::byte{0xFF}, std::byte{0xFF}};

} // namespace arcane::contracts::map_transition_screen
