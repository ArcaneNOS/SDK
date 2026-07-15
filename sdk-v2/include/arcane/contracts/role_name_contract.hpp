#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::role_name {

// Arcane.exe 0.9.3.3252, FUN_0056b1e0. EBP is the draw frame and EBX is the player.
inline constexpr std::uint32_t draw_setup_rva = 0x0016C288U;
inline constexpr std::array<std::byte, 9> draw_setup_signature{
    std::byte{0x8B}, std::byte{0x4D}, std::byte{0xF0},
    std::byte{0x8A}, std::byte{0x55}, std::byte{0xEF},
    std::byte{0x8B}, std::byte{0x45}, std::byte{0xF4}};

inline constexpr std::uint32_t entity_type_offset = 0x04U;
inline constexpr std::uint8_t player_entity_type = 0x01U;
inline constexpr std::uint32_t player_name_offset = 0x1F8U;
inline constexpr std::uint32_t player_role_offset = 0x20CU;
inline constexpr std::intptr_t draw_color_offset = -0x10;
inline constexpr std::intptr_t draw_text_offset = -0x0C;

} // namespace arcane::contracts::role_name
