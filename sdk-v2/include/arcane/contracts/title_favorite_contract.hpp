#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::title_favorite {

// Arcane.exe 0.9.3.3252. Ghidra FUN_00571d28 constructs the stock UI manager,
// writes it to 0x0091DDD0, and FUN_0065124c stores the title window at +0xA248.
// FUN_00667e38 establishes the title-window fields and FUN_0066988c rebuilds
// its visible rows. VAs below are represented as image-relative RVAs.
inline constexpr std::uint32_t ui_manager_global_rva = 0x0051DDD0U;
inline constexpr std::uint32_t ui_manager_class_rva = 0x00216484U;
inline constexpr std::uint32_t title_window_offset = 0x0000A248U;

inline constexpr std::uint32_t title_window_class_rva = 0x002156C8U;
inline constexpr std::size_t title_window_required_size = 0x150U;
inline constexpr std::uint32_t left_panel_offset = 0xB4U;
inline constexpr std::uint32_t title_list_offset = 0xBCU;
inline constexpr std::uint32_t scroll_list_offset = 0xC0U;
inline constexpr std::uint32_t title_button_offset = 0xC4U;
inline constexpr std::uint32_t selected_row_frame_offset = 0xC8U;
inline constexpr std::uint32_t title_text_layer_offset = 0xCCU;
inline constexpr std::uint32_t first_stock_buttons_offset = 0xD0U;
inline constexpr std::uint32_t second_stock_buttons_offset = 0x100U;

inline constexpr std::uint32_t title_list_items_offset = 0x04U;
inline constexpr std::uint32_t title_list_length_offset = 0x08U;
inline constexpr std::uint32_t title_list_capacity_offset = 0x0CU;
inline constexpr std::size_t title_capacity = 512U;

inline constexpr std::uint32_t title_record_client_id_offset = 0x04U;
inline constexpr std::uint32_t title_record_status_offset = 0x18U;
inline constexpr std::uint32_t title_record_display_index_offset = 0x1CU;
inline constexpr std::size_t title_record_required_size = 0x20U;
inline constexpr std::uint32_t favorite_status_flag = 0x08U;

inline constexpr std::uint32_t scroll_offset_offset = 0xA0U;
inline constexpr std::size_t visible_row_count = 12U;

inline constexpr std::uint32_t refresh_rva = 0x0026988CU;
inline constexpr std::array<std::byte, 9> refresh_signature{
    std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC},
    std::byte{0x83}, std::byte{0xC4}, std::byte{0xD0},
    std::byte{0x53}, std::byte{0x56}, std::byte{0x57}};

inline constexpr std::array<std::uint32_t, 4> refresh_call_rvas{{
    0x00268DDBU,
    0x00268F10U,
    0x00269780U,
    0x0026A017U,
}};
inline constexpr std::array<std::array<std::byte, 5>, 4> refresh_call_signatures{{
    {std::byte{0xE8}, std::byte{0xAC}, std::byte{0x0A}, std::byte{0x00}, std::byte{0x00}},
    {std::byte{0xE8}, std::byte{0x77}, std::byte{0x09}, std::byte{0x00}, std::byte{0x00}},
    {std::byte{0xE8}, std::byte{0x07}, std::byte{0x01}, std::byte{0x00}, std::byte{0x00}},
    {std::byte{0xE8}, std::byte{0x70}, std::byte{0xF8}, std::byte{0xFF}, std::byte{0xFF}},
}};

} // namespace arcane::contracts::title_favorite
