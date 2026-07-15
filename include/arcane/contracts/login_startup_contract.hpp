#pragma once

#include <array>
#include <cstdint>

namespace arcane::contracts::login_startup {

// Arcane.exe 0.9.3.3252. FUN_004eb6fc compares the configured language mode
// before continuing the NoS0577 build path. Both verified executable variants
// share the CMP; the CDN image has the success branch pre-patched while the
// ArcaneLocalhost image retains the stock JE.
inline constexpr std::uint32_t language_compare_rva = 0x000EB716U;
inline constexpr std::uint32_t language_gate_rva = 0x000EB718U;
inline constexpr std::array<std::byte, 2> language_compare{
    std::byte{0x3B}, std::byte{0xD8}};
inline constexpr std::array<std::byte, 2> stock_gate{
    std::byte{0x74}, std::byte{0x5B}};
inline constexpr std::array<std::byte, 2> sdk_gate{
    std::byte{0xEB}, std::byte{0x5B}};

} // namespace arcane::contracts::login_startup
