#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::standard_info {

// Arcane.exe 0.9.3.3252. FUN_00571d28 calls FUN_0065124c with the class
// pointer at 0x00616484, then stores the returned manager at 0x0091DDD0.
// The manager is the stock TNTNewCharacterStandardInfoWidget used here.
inline constexpr std::uint32_t manager_global_rva = 0x0051DDD0U;
inline constexpr std::uint32_t manager_class_rva = 0x00216484U;
inline constexpr std::size_t manager_required_size = 0xAC08U;

inline constexpr std::uint32_t close_button_offset = 0xC8U;
inline constexpr std::uint32_t question_button_offset = 0xCCU;
inline constexpr std::uint32_t header_widgets_offset = 0xD4U;
inline constexpr std::uint32_t colored_labels_offset = 0xE8U;
inline constexpr std::uint32_t player_labels_offset = 0xECU;
inline constexpr std::uint32_t equipment_widgets_offset = 0xF0U;
inline constexpr std::uint32_t left_stats_panel_offset = 0x180U;
inline constexpr std::uint32_t player_stat_icons_offset = 0x248U;
inline constexpr std::uint32_t partner_labels_offset = 0x334U;
inline constexpr std::uint32_t partner_equipment_icons_offset = 0x338U;
inline constexpr std::uint32_t partner_top_widgets_offset = 0x340U;
inline constexpr std::uint32_t partner_equipment_panels_offset = 0x358U;
inline constexpr std::uint32_t partner_lower_right_icons_offset = 0x390U;
inline constexpr std::uint32_t partner_right_panels_offset = 0x420U;
inline constexpr std::uint32_t partner_specialist_icons_offset = 0x448U;
inline constexpr std::uint32_t partner_right_value_labels_offset = 0x488U;
inline constexpr std::uint32_t partner_dropdown_buttons_offset = 0x49CU;
inline constexpr std::uint32_t partner_dropdown_arrow_offset = 0x4ACU;
inline constexpr std::uint32_t partner_right_buttons_offset = 0x4B4U;
inline constexpr std::uint32_t partner_right_column_icons_offset = 0x544U;
inline constexpr std::uint32_t partner_lower_right_buttons_offset = 0x5A4U;
inline constexpr std::uint32_t partner_upper_right_icons_offset = 0x634U;
inline constexpr std::uint32_t partner_skill_icons_offset = 0x694U;
inline constexpr std::uint32_t partner_stat_icons_offset = 0x6F4U;
inline constexpr std::uint32_t pet_labels_offset = 0x72CU;
inline constexpr std::uint32_t pet_stat_icons_offset = 0x734U;
inline constexpr std::uint32_t left_panel_offset = 0xA214U;
inline constexpr std::uint32_t center_panel_offset = 0xA218U;
inline constexpr std::uint32_t right_panel_offset = 0xA21CU;
inline constexpr std::uint32_t first_sp_glow_offset = 0xA224U;
inline constexpr std::uint32_t second_sp_glow_offset = 0xA228U;

inline constexpr std::uint32_t label_line_count_offset = 0x72U;
inline constexpr std::uint32_t label_positions_offset = 0x8CU;
inline constexpr std::uint32_t custom_panel_image_padding_offset = 0x91U;
inline constexpr std::size_t maximum_label_lines = 64U;
// The live Arcane 0.9.3.3252 standard-info manager currently owns 446 children
// in a list whose allocated capacity is 556. Keep a bounded ceiling, but do not
// reject that valid stock allocation.
inline constexpr std::size_t maximum_children = 1024U;

// Constructor immediates validated in Ghidra in FUN_0065124c and
// FUN_0065af2c. Runtime reconciliation repairs an already-created manager;
// these exact reversible patches make newly-created rows start at the final
// coordinates and avoid a one-frame stock layout flash.
inline constexpr std::uint32_t base_offset_immediate_rva = 0x002512A4U;
inline constexpr std::uint32_t base_offset_instruction_rva = 0x002512A1U;
inline constexpr std::uint32_t center_width_immediate_rva = 0x00251519U;
inline constexpr std::uint32_t center_width_instruction_rva = 0x00251518U;
inline constexpr std::uint32_t right_panel_x_immediate_rva = 0x002515AAU;
inline constexpr std::uint32_t right_panel_x_instruction_rva = 0x002515A9U;
inline constexpr std::uint32_t stock_base_offset = 0x1DU;
inline constexpr std::uint32_t sdk_base_offset = 0x95U;
inline constexpr std::uint32_t stock_center_width = 0x8FU;
inline constexpr std::uint32_t sdk_center_width = 0x103U;
inline constexpr std::uint32_t stock_right_panel_x = 0x17DU;
inline constexpr std::uint32_t sdk_right_panel_x = 0x219U;

inline constexpr std::array<std::uint32_t, 10> pet_training_x_immediate_rvas{{
    0x0025B557U,
    0x0025B5A8U,
    0x0025B5F9U,
    0x0025B6CBU,
    0x0025B830U,
    0x0025B8B7U,
    0x0025B93DU,
    0x0025B9C4U,
    0x0025BA4BU,
    0x0025BACEU,
}};
inline constexpr std::uint16_t stock_pet_training_x = 0x0187U;
inline constexpr std::uint16_t sdk_pet_training_x = 0x0222U;

inline constexpr std::size_t header_widget_count = 5U;
inline constexpr std::size_t equipment_widget_count = 36U;
inline constexpr std::size_t player_stat_count = 15U;
inline constexpr std::size_t partner_stat_count = 12U;
inline constexpr std::size_t partner_dropdown_count = 4U;

} // namespace arcane::contracts::standard_info
