#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::minimap {

// Arcane.exe 0.9.3.3252. Verified in Ghidra FUN_006f09b8 and against PE bytes.
inline constexpr std::uint32_t selector_refresh_call_rva = 0x002F10F2U;
inline constexpr std::uint32_t selector_refresh_original_rva = 0x001990A0U;
inline constexpr std::array<std::byte, 5> selector_refresh_call_signature{
    std::byte{0xE8}, std::byte{0xA9}, std::byte{0x7F}, std::byte{0xEA}, std::byte{0xFF}};

// Ghidra resolves [0x0078C120] to this relocated writable global.
inline constexpr std::uint32_t widget_global_rva = 0x0051DF14U;
inline constexpr std::uint32_t image_widget_offset = 0xC8U;
inline constexpr std::uint32_t selector_count_offset = 0x160U;

inline constexpr std::int32_t image_left = 9;
inline constexpr std::int32_t stock_top = 48;
inline constexpr std::int32_t compact_top = 30;
inline constexpr std::int32_t image_right = 155;
inline constexpr std::int32_t image_bottom = 194;

} // namespace arcane::contracts::minimap
