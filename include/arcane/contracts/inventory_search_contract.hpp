#pragma once

#include <cstddef>
#include <cstdint>

namespace arcane::contracts::inventory_search {

// Arcane.exe 0.9.3.3252. Ghidra and the live ArcaneLocalhost full-memory dump
// agree on this object graph:
// - FUN_00571D28 constructs the stock Inventory form and stores it in
//   DAT_0091DDD4.
// - FUN_00576410 owns the live inventory refresh path and repeatedly resolves
//   the same global.
// - The form's direct children contain sixty 42x42 stock item slots arranged
//   as six columns by ten rows. Each slot stores its slot-data pointer at
//   +0xB0. FUN_004CEA00 stores the item-data pointer at slot-data +0x08;
//   item-data +0x00 is the item vnum. Slot-data +0x0C is the item's auxiliary
//   value from item-data +0x4A and must not be used as a vnum.
inline constexpr std::uint32_t root_global_rva = 0x0051DDD4U;
inline constexpr std::uint32_t root_class_pointer_rva = 0x001AB9B4U;
inline constexpr std::uint32_t root_vtable_rva = 0x001ABA00U;
inline constexpr std::size_t root_required_size = 0x24U;

inline constexpr std::uint32_t item_slot_vtable_rva = 0x00334D34U;
inline constexpr std::size_t item_slot_required_size = 0xB4U;
inline constexpr std::uint32_t slot_data_offset = 0xB0U;
inline constexpr std::uint32_t slot_item_data_offset = 0x08U;
inline constexpr std::size_t slot_data_required_size = 0x0CU;
inline constexpr std::uint32_t item_vnum_offset = 0x00U;
inline constexpr std::size_t item_data_required_size = 0x04U;

inline constexpr std::int32_t grid_left = 16;
inline constexpr std::int32_t grid_top = 46;
inline constexpr std::int32_t grid_columns = 6;
inline constexpr std::int32_t grid_rows = 10;
inline constexpr std::int32_t grid_column_stride = 44;
inline constexpr std::int32_t grid_row_stride = 43;
inline constexpr std::int32_t slot_width = 42;
inline constexpr std::int32_t slot_height = 42;
inline constexpr std::size_t maximum_slots =
    static_cast<std::size_t>(grid_columns * grid_rows);

// The title occupies x=4..84 and the first stock header button starts at
// x=271. This rectangle uses the verified free header space between them.
inline constexpr std::int32_t search_left = 89;
inline constexpr std::int32_t search_top = 5;
inline constexpr std::int32_t search_width = 176;
inline constexpr std::int32_t search_height = 21;
inline constexpr std::int32_t clear_left = 153;

} // namespace arcane::contracts::inventory_search
