#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::dragon_fairy {

inline constexpr std::uint32_t setup_call_rva = 0x001A4836U;
inline constexpr std::uint32_t setup_original_rva = 0x001A3C20U;
inline constexpr std::uint32_t setup_continue_rva = 0x001A483BU;
inline constexpr std::array<std::byte, 5> setup_call_bytes{
    std::byte{0xE8}, std::byte{0xE5}, std::byte{0xF3}, std::byte{0xFF}, std::byte{0xFF}};

inline constexpr std::uint32_t solid_render_rva = 0x00098C14U;
inline constexpr std::uint32_t solid_render_continue_rva = 0x00098C1AU;
inline constexpr std::array<std::byte, 6> solid_render_prologue{
    std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC},
    std::byte{0x83}, std::byte{0xC4}, std::byte{0xB4}};

inline constexpr std::uint32_t custom_visual_id = 67U;
inline constexpr std::uint32_t stock_visual_id = 66U;
inline constexpr std::uint32_t render_key = 0x4FB09103U;
inline constexpr std::uint32_t water_effect_texture_key = 0x4FB09113U;
inline constexpr std::uint32_t water_effect_geometry_key = 0x4FB09199U;
inline constexpr std::uint32_t scale_bits = 0x3FC00000U;
inline constexpr std::uint32_t solid_source_blend = 0x00000302U;
inline constexpr std::uint32_t solid_destination_blend = 0x00000303U;

} // namespace arcane::contracts::dragon_fairy
