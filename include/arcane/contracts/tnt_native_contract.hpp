#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::tnt {

struct function_contract final {
    std::uint32_t rva;
    const char* ghidra_name;
    std::array<std::byte, 16> entry_signature;
    std::size_t signature_size;
};

// Arcane.exe 0.9.3.3252. Each entry was checked in Ghidra and against the PE bytes.
inline constexpr std::array<function_contract, 24> functions{{
    {0x000A47C8U, "FUN_004a47c8", {std::byte{0x53}, std::byte{0x56}, std::byte{0x84}, std::byte{0xD2}, std::byte{0x74}, std::byte{0x08}}, 6},
    {0x000A1CD4U, "FUN_004a1cd4", {std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC}, std::byte{0x83}, std::byte{0xC4}, std::byte{0xF4}}, 6},
    {0x000A657CU, "FUN_004a657c", {std::byte{0x53}, std::byte{0x56}, std::byte{0x84}, std::byte{0xD2}, std::byte{0x74}, std::byte{0x08}}, 6},
    {0x000A5560U, "FUN_004a5560", {std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC}, std::byte{0x51}, std::byte{0x53}, std::byte{0x56}}, 6},
    {0x000A57C0U, "FUN_004a57c0", {std::byte{0x53}, std::byte{0x56}, std::byte{0x84}, std::byte{0xD2}, std::byte{0x74}, std::byte{0x08}}, 6},
    {0x00218C14U, "FUN_00618c14", {std::byte{0x53}, std::byte{0x56}, std::byte{0x84}, std::byte{0xD2}, std::byte{0x74}, std::byte{0x08}}, 6},
    {0x0007C888U, "FUN_0047c888", {std::byte{0x53}, std::byte{0x56}, std::byte{0x57}, std::byte{0x83}, std::byte{0xC4}, std::byte{0xF8}}, 6},
    {0x0007CA1CU, "FUN_0047ca1c", {std::byte{0x88}, std::byte{0x50}, std::byte{0x18}, std::byte{0xC3}}, 4},
    {0x0007CA0CU, "FUN_0047ca0c", {std::byte{0x88}, std::byte{0x50}, std::byte{0x19}, std::byte{0xC3}}, 4},
    {0x000059ACU, "FUN_004059ac", {std::byte{0x53}, std::byte{0x56}, std::byte{0x57}, std::byte{0x55}, std::byte{0x81}, std::byte{0xC4}}, 6},
    {0x000A4D44U, "FUN_004a4d44", {std::byte{0x53}, std::byte{0x56}, std::byte{0x57}, std::byte{0x8B}, std::byte{0xF1}, std::byte{0x8B}}, 6},
    {0x000A4D98U, "FUN_004a4d98", {std::byte{0x8B}, std::byte{0xCA}, std::byte{0x88}, std::byte{0x88}, std::byte{0x88}, std::byte{0x00}}, 6},
    {0x000A536CU, "FUN_004a536c", {std::byte{0x66}, std::byte{0x89}, std::byte{0x90}, std::byte{0xAA}, std::byte{0x00}, std::byte{0x00}}, 6},
    {0x000A5344U, "FUN_004a5344", {std::byte{0x53}, std::byte{0x8B}, std::byte{0xD8}, std::byte{0x8B}, std::byte{0x02}, std::byte{0x89}}, 6},
    {0x000A724CU, "FUN_004a724c", {std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC}, std::byte{0x33}, std::byte{0xC9}, std::byte{0x51}}, 6},
    {0x000A7410U, "FUN_004a7410", {std::byte{0x53}, std::byte{0x56}, std::byte{0x8B}, std::byte{0xF2}, std::byte{0x8B}, std::byte{0xD8}}, 6},
    {0x0033ED34U, "FUN_0073ed34", {std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC}, std::byte{0x51}, std::byte{0x53}, std::byte{0x84}}, 6},
    {0x000D2838U, "FUN_004d2838", {std::byte{0x53}, std::byte{0x56}, std::byte{0x8B}, std::byte{0xCA}, std::byte{0x8B}, std::byte{0xF0}}, 6},
    {0x000CEA00U, "FUN_004cea00", {std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC}, std::byte{0x53}, std::byte{0x56}, std::byte{0x57}}, 6},
    {0x0001CD50U, "FUN_0041cd50", {std::byte{0x53}, std::byte{0x33}, std::byte{0xC9}, std::byte{0xEB}, std::byte{0x01}, std::byte{0x41}}, 6},
    {0x0001CDE8U, "FUN_0041cde8", {std::byte{0x53}, std::byte{0x56}, std::byte{0x57}, std::byte{0x55}, std::byte{0x8B}, std::byte{0xF1}}, 6},
    {0x000D3B88U, "FUN_004d3b88", {std::byte{0x53}, std::byte{0x8B}, std::byte{0xD8}, std::byte{0x8B}, std::byte{0xC3}, std::byte{0xE8}}, 6},
    {0x0033EE58U, "FUN_0073ee58", {std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC}, std::byte{0x51}, std::byte{0x53}, std::byte{0x56}}, 6},
    {0x0033EF5CU, "FUN_0073ef5c", {std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC}, std::byte{0x51}, std::byte{0x53}, std::byte{0x88}}, 6},
}};

// The bottom-button owner is a live widget. Its battle-pass button shares the
// full-screen HUD parent used by SDK-owned top-level forms. Do not use
// 0x0038EA88 here: that global contains a stock manager/holder rather than a
// widget and cannot safely own TNT children.
inline constexpr std::uint32_t bottom_button_owner_global_rva = 0x0051E0C8U;
inline constexpr std::uint32_t bottom_button_battle_pass_offset = 0xC8U;
inline constexpr std::uint32_t panel_class_rva = 0x0009E528U;
inline constexpr std::uint32_t labels_class_rva = 0x0009DF70U;
inline constexpr std::uint32_t form_class_rva = 0x0009EAA4U;
inline constexpr std::uint32_t text_button_class_rva = 0x0009E704U;
inline constexpr std::uint32_t graphic_button_class_rva = 0x0009E7DCU;
inline constexpr std::uint32_t gauge_class_rva = 0x00214DF4U;
inline constexpr std::uint32_t icon_slot_class_rva = 0x00334CE8U;

inline constexpr std::uint32_t panel_ctor_rva = 0x000A47C8U;
inline constexpr std::uint32_t labels_ctor_rva = 0x000A1CD4U;
inline constexpr std::uint32_t form_ctor_rva = 0x000A657CU;
inline constexpr std::uint32_t text_button_ctor_rva = 0x000A5560U;
inline constexpr std::uint32_t graphic_button_ctor_rva = 0x000A57C0U;
inline constexpr std::uint32_t gauge_ctor_rva = 0x00218C14U;
inline constexpr std::uint32_t icon_slot_ctor_rva = 0x0033ED34U;
inline constexpr std::uint32_t icon_slot_set_primary_image_rva = 0x0033F06CU;

inline constexpr std::uint32_t set_bounds_rva = 0x0007C888U;
inline constexpr std::uint32_t set_visible_rva = 0x0007CA1CU;
inline constexpr std::uint32_t set_interactive_rva = 0x0007CA0CU;
inline constexpr std::uint32_t wide_from_pchar_len_rva = 0x000059ACU;
inline constexpr std::uint32_t panel_set_image_rva = 0x000A4D44U;
inline constexpr std::uint32_t panel_set_mode_rva = 0x000A4D98U;
inline constexpr std::uint32_t panel_set_stretch_rva = 0x000A5344U;
inline constexpr std::uint32_t graphic_button_set_state_count_rva = 0x000A536CU;
// Stock title-window checkbox descriptors verified from FUN_0066988c and the
// live Arcane.exe 0.9.3.3252 title window.
inline constexpr std::uint32_t title_favorite_check_descriptor_pointer_rva =
    0x0038D168U;
inline constexpr std::uint32_t title_favorite_active_check_descriptor_pointer_rva =
    0x0038F79CU;
inline constexpr std::uint32_t gauge_set_max_rva = 0x000A724CU;
inline constexpr std::uint32_t gauge_set_value_rva = 0x000A7410U;
inline constexpr std::uint32_t gauge_set_track_rva = 0x000A70E8U;
inline constexpr std::uint32_t gauge_set_fill_rva = 0x000A70F8U;
inline constexpr std::uint32_t form_enable_move_rva = 0x000A65F4U;
inline constexpr std::uint32_t child_list_index_of_rva = 0x0001CD50U;
inline constexpr std::uint32_t child_list_move_rva = 0x0001CDE8U;
inline constexpr std::uint32_t widget_child_list_offset = 0x20U;

// Stock item-slot path verified from FUN_00587ec4 and FUN_005c923c. The slot
// initializer expects the same context used by the client's working reward
// slots (and by the previous SDK implementation); 0x000CBDE8 is a different
// global and leaves the constructed slot without slot data.
inline constexpr std::uint32_t item_data_list_global_rva = 0x0038CA64U;
inline constexpr std::uint32_t item_slot_context_global_rva = 0x000CBD2CU;
inline constexpr std::uint32_t item_lookup_rva = 0x000D2838U;
inline constexpr std::uint32_t item_slot_initialize_rva = 0x000CEA00U;
inline constexpr std::uint32_t missing_item_data_rva = 0x003868BCU;
inline constexpr std::size_t icon_slot_required_size = 0xD4U;
inline constexpr std::size_t item_data_required_size = 0x161U;
inline constexpr std::size_t item_slot_data_required_size = 0x22U;
inline constexpr std::uint32_t item_slot_storage_offset = 0xB0U;
inline constexpr std::uint32_t item_slot_kind_offset = 0xB4U;
inline constexpr std::uint32_t item_slot_type_offset = 0xB6U;
inline constexpr std::uint32_t item_slot_auxiliary_offset = 0x4AU;
inline constexpr std::uint32_t item_type_offset = 0x5CU;
inline constexpr std::uint32_t item_slot_amount_offset = 0x20U;
inline constexpr std::uint8_t item_slot_kind = 0x0DU;
// FUN_005d25b4 assigns the localized name pointer at item-data +0x38 into
// stock item-name labels. It is independent from the item description field.
inline constexpr std::uint32_t item_name_offset = 0x38U;

// Buff-card slot path verified from FUN_0073ee58, FUN_0073ef5c and
// the card lookup/slot initialization path used by the stock UI.
inline constexpr std::uint32_t buff_card_data_list_global_rva = 0x0038D198U;
inline constexpr std::uint32_t buff_card_lookup_rva = 0x000D3B88U;
inline constexpr std::uint32_t buff_card_missing_data_rva = 0x00386788U;
inline constexpr std::uint32_t buff_card_slot_context_global_rva = 0x000CBD2CU;
inline constexpr std::uint32_t buff_card_slot_mouse_rva = 0x0033EE58U;
inline constexpr std::uint32_t buff_card_slot_mouse_release_rva = 0x0033EF5CU;
inline constexpr std::uint32_t buff_card_duration_offset = 0x0CU;
inline constexpr std::uint32_t buff_card_auxiliary_offset = 0xB0U;
inline constexpr std::uint8_t buff_card_slot_kind = 9U;
inline constexpr std::uint8_t buff_card_slot_data_kind = 10U;

inline constexpr std::uint32_t frame_descriptor_rva = 0x0038E4E0U;
inline constexpr std::uint32_t frame_stretch_descriptor_rva = 0x0038F9ECU;
inline constexpr std::uint32_t frame_sheet = 0x5F000041U;
inline constexpr std::uint32_t body_descriptor_rva = 0x0038E650U;
inline constexpr std::uint32_t body_stretch_descriptor_rva = 0x0038BD84U;
inline constexpr std::uint32_t close_normal_descriptor_rva = 0x0038D6ECU;
inline constexpr std::uint32_t close_hover_descriptor_rva = 0x0038D948U;
inline constexpr std::uint32_t close_down_descriptor_rva = 0x0038C408U;
// Stock two-state text-button descriptors used by FUN_00772630 and
// FUN_00774ffc. The global stores a pointer to two consecutive 8-byte
// descriptors (normal and pressed/hover state).
inline constexpr std::uint32_t text_button_descriptor_pointer_rva = 0x0038E978U;
inline constexpr std::uint32_t text_button_sheet = 0x5F000045U;
inline constexpr std::uint32_t gauge_sheet = 0x5F000030U;
inline constexpr std::uint32_t gauge_track_descriptor_rva = 0x0038CDECU;
inline constexpr std::uint32_t gauge_fill_descriptor_rva = 0x0038D4C4U;

} // namespace arcane::contracts::tnt
