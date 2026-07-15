#pragma once

#include <cstddef>
#include <cstdint>

namespace arcane::contracts::postbox_bulk_delete {

// Arcane.exe 0.9.3.3252. Ghidra traces:
// - FUN_005866D0 constructs the 1024x768 shop/postbox root.
// - FUN_00581ECC constructs the postbox page stored at root + 0xF0.
// - FUN_00581484 constructs the Received list stored at page + 0xD8.
// - FUN_0057FB44 constructs its parcel rows; the stock blue X sends
//   "pcl 5 <mail-slot>" from the callback adjacent to 0x00580034.
// Arcane's SDK/server extension uses "pcl 6 0" for one authoritative bulk
// request; the server replies with the stock "parcel 7 1 <mail-slot>" update
// for every removed row so the native UI remains the source of display state.
inline constexpr std::uint32_t root_global_rva = 0x0051E050U;
inline constexpr std::uint32_t root_class_pointer_rva = 0x0017BCC8U;
inline constexpr std::uint32_t root_vtable_rva = 0x0017BD14U;
inline constexpr std::size_t root_required_size = 0x11CU;

inline constexpr std::uint32_t postbox_page_offset = 0xF0U;
inline constexpr std::uint32_t page_class_pointer_rva = 0x0017BAA4U;
inline constexpr std::uint32_t page_vtable_rva = 0x0017BAF0U;
inline constexpr std::size_t page_required_size = 0x110U;

inline constexpr std::uint32_t received_list_offset = 0xD8U;
inline constexpr std::uint32_t list_class_pointer_rva = 0x0017B9DCU;
inline constexpr std::uint32_t list_vtable_rva = 0x0017BA28U;
inline constexpr std::size_t list_required_size = 0x98U;

inline constexpr std::uint32_t maximum_visible_parcels = 50U;

} // namespace arcane::contracts::postbox_bulk_delete
