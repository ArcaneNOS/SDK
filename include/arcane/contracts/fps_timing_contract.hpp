#pragma once

#include <array>
#include <cstdint>

namespace arcane::contracts::fps_timing {

// Arcane.exe 0.9.3.3252. Ghidra xrefs show the sleep interval at 0x007859D0.
// FUN_0077d030 subtracts the elapsed render time from this value and passes the
// remainder to SleepEx. A zero interval always falls through to SleepEx(0, 0),
// turning the render loop into a CPU-heavy scheduler yield. Keep the fastest
// stock interval instead: it still permits roughly 333 FPS while guaranteeing
// a real frame budget on fast machines.
inline constexpr std::uint32_t timer_rva = 0x003859D0U;
inline constexpr std::uint32_t indexed_selector_write_rva = 0x000B5FAAU;
inline constexpr std::uint32_t fallback_selector_write_rva = 0x000B5FB9U;
inline constexpr std::array<std::int32_t, 7> stock_values_ms{
    32, 16, 13, 10, 7, 6, 3};
inline constexpr std::int32_t high_fps_value_ms = 3;

} // namespace arcane::contracts::fps_timing
