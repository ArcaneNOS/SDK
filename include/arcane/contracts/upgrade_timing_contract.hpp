#pragma once

#include <array>
#include <cstdint>

namespace arcane::contracts::upgrade_timing {

// Immediate operands of the 23 decoded `push 5000` instructions in
// FUN_0072fbcc. Each site is also guarded by the surrounding 6A FE 68 prefix
// and its one-byte following push opcode before the transaction begins.
inline constexpr std::array<std::uint32_t, 23> duration_immediate_rvas{
    0x0032FE09U, 0x0032FE35U, 0x0032FE61U, 0x0032FE8DU,
    0x0032FEB9U, 0x0032FEE5U, 0x0032FF11U, 0x0032FF3DU,
    0x0032FF69U, 0x0032FF95U, 0x0032FFC1U, 0x0032FFEDU,
    0x00330019U, 0x00330045U, 0x00330071U, 0x0033009DU,
    0x003300C9U, 0x003300F5U, 0x00330127U, 0x00330157U,
    0x00330187U, 0x003301BAU, 0x003301E7U,
};

inline constexpr std::uint32_t stock_duration_ms = 5'000U;
inline constexpr std::uint32_t sdk_duration_ms = 1'000U;

} // namespace arcane::contracts::upgrade_timing
