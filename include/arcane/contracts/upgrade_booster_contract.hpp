#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::upgrade_booster {

// Arcane.exe 0.9.3.3252. The singleton writes/class pointers were checked in
// FUN_00571d28 and the dedicated send call was decoded at 0x007313EB.
inline constexpr std::uint32_t card_global_rva = 0x0051E110U;
inline constexpr std::uint32_t card_vtable_rva = 0x0028E178U;
inline constexpr std::uint32_t widget_open_vtable_offset = 0x48U;
inline constexpr std::size_t card_required_size = 0x148U;
inline constexpr std::uint32_t card_selected_slot_offset = 0xD8U;
inline constexpr std::uint32_t card_background_offset = 0xD4U;
inline constexpr std::uint32_t card_stock_button_offset = 0x124U;
inline constexpr std::uint32_t card_busy_offset = 0x12DU;

inline constexpr std::uint32_t equipment_global_rva = 0x0051DE58U;
inline constexpr std::uint32_t equipment_vtable_rva = 0x0028D410U;
inline constexpr std::size_t equipment_required_size = 0x22CU;
// Absolute wopen data argument. This is not the outgoing up_gr packet type.
inline constexpr std::uint32_t equipment_window_data_offset = 0x64U;
inline constexpr std::uint32_t equipment_selected_slot_offset = 0xCCU;
inline constexpr std::uint32_t equipment_selected_state_offset = 0xE0U;
inline constexpr std::uint32_t equipment_stock_button_offset = 0x220U;
inline constexpr std::uint32_t equipment_busy_offset = 0x228U;

inline constexpr std::uint32_t scroll_selector_global_rva = 0x0051E00CU;
inline constexpr std::uint32_t scroll_selector_vtable_rva = 0x001AB13CU;
inline constexpr std::size_t scroll_selector_required_size = 0x2DCU;
inline constexpr std::uint32_t navigation_global_rva = 0x0051E0DCU;
inline constexpr std::uint32_t navigation_vtable_rva = 0x0028EFD0U;
inline constexpr std::size_t navigation_required_size = 0xE4U;
inline constexpr std::uint32_t navigation_buttons_offset = 0xB0U;
inline constexpr std::size_t navigation_button_count = 6U;
inline constexpr std::uint32_t navigation_menu_id_offset = 0x60U;
inline constexpr std::uint32_t navigation_bet_menu_id = 25U;

inline constexpr std::uint32_t send_callsite_rva = 0x003313EBU;
inline constexpr std::uint32_t packet_send_rva = 0x000EB078U;
inline constexpr std::array<std::byte, 5> send_callsite_signature{
    std::byte{0xE8}, std::byte{0x88}, std::byte{0x9C}, std::byte{0xDB}, std::byte{0xFF}};

inline constexpr std::uint32_t quick_slot_state_offset = 0xB0U;
inline constexpr std::uint32_t selected_level_offset = 0x23U;
inline constexpr std::uint32_t selected_identity_a_offset = 0x10U;
inline constexpr std::uint32_t selected_identity_b_offset = 0x1CU;
inline constexpr std::uint32_t selected_identity_c_offset = 0x20U;

} // namespace arcane::contracts::upgrade_booster
