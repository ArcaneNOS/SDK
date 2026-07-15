#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::rank_icon {

inline constexpr std::uint32_t reputation_draw_three_rva = 0x0016B6DCU;
inline constexpr std::uint32_t reputation_draw_two_rva = 0x0016BC3BU;
inline constexpr std::uint32_t reputation_draw_one_rva = 0x0016C074U;
inline constexpr std::uint32_t role_draw_rva = 0x0016C1BAU;

inline constexpr std::array<std::byte, 8> reputation_draw_signature{
    std::byte{0xA1}, std::byte{0xBC}, std::byte{0xFA}, std::byte{0x78},
    std::byte{0x00}, std::byte{0x8B}, std::byte{0x40}, std::byte{0x08}};
inline constexpr std::array<std::byte, 7> role_draw_signature{
    std::byte{0xA1}, std::byte{0xDC}, std::byte{0xF2}, std::byte{0x78},
    std::byte{0x00}, std::byte{0x8B}, std::byte{0x00}};

inline constexpr std::uint32_t reputation_renderer_storage_rva = 0x0038FABCU;
inline constexpr std::uint32_t role_renderer_storage_rva = 0x0038F2DCU;
inline constexpr std::uint32_t icon_tint_rva = 0x0038A55CU;
inline constexpr std::uint32_t pack_point_rva = 0x0005B5D8U;
inline constexpr std::uint32_t build_scaled_transform_rva = 0x0005B8C8U;
inline constexpr std::uint32_t draw_scaled_icon_rva = 0x00097A30U;
inline constexpr std::uint32_t setup_icon_sheet_rva = 0x00091C18U;

inline constexpr std::size_t entity_type_offset = 0x04;
inline constexpr std::size_t character_id_offset = 0x08;
inline constexpr std::size_t reputation_flags_offset = 0x224;
inline constexpr std::size_t reputation_flags_size = 3;
inline constexpr std::size_t loaded_icon_image_id_offset = 0xC8;
inline constexpr std::size_t layout_width_offset = 0x12;
inline constexpr std::size_t layout_height_offset = 0x14;
inline constexpr std::uint8_t player_entity_type = 1;
inline constexpr std::size_t reputation_renderer_slot = 8;

} // namespace arcane::contracts::rank_icon
