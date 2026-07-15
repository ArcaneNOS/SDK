#pragma once

#include <array>
#include <cstdint>

namespace arcane::contracts::fps_timing {

// Arcane.exe 0.9.3.3252. Ghidra xrefs show the sleep interval at 0x007859D0
// read by FUN_004b4d88/FUN_004b61a8 and the frame wait functions. The exact
// A3 writes at 0x004B5FAA and 0x004B5FB9 select the configured stock value.
inline constexpr std::uint32_t timer_rva = 0x003859D0U;
inline constexpr std::uint32_t indexed_selector_write_rva = 0x000B5FAAU;
inline constexpr std::uint32_t fallback_selector_write_rva = 0x000B5FB9U;
inline constexpr std::array<std::int32_t, 7> stock_values_ms{
    32, 16, 13, 10, 7, 6, 3};
inline constexpr std::int32_t unlocked_value_ms = 0;

} // namespace arcane::contracts::fps_timing
