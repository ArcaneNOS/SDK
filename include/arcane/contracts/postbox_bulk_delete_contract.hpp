#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::postbox_bulk_delete {

// Arcane.exe 0.9.3.3252. Ghidra traces:
// - FUN_005866D0 constructs the 1024x768 shop/postbox root.
// - FUN_00584C04 constructs the Postbox page stored at root + 0xF8.
// - That constructor builds the Received header directly on the page and
//   stores its parcel list at page + 0x84. FUN_00581484 constructs the list.
// - The Received list uses row type 8 (FUN_0057FB44); its stock blue X sends
//   "pcl 5 <mail-slot>" from the callback adjacent to 0x00580034.
// Arcane's SDK/server extension uses "pcl 6 0" for one authoritative bulk
// request; the server replies with the stock "parcel 7 1 <mail-slot>" update
// for every removed row so the native UI remains the source of display state.
inline constexpr std::uint32_t root_global_rva = 0x0051E050U;
inline constexpr std::uint32_t root_class_pointer_rva = 0x0017BCC8U;
inline constexpr std::uint32_t root_vtable_rva = 0x0017BD14U;
inline constexpr std::size_t root_required_size = 0x11CU;

inline constexpr std::uint32_t postbox_page_offset = 0xF8U;
inline constexpr std::uint32_t page_class_pointer_rva = 0x0017BC14U;
inline constexpr std::uint32_t page_vtable_rva = 0x0017BC60U;
inline constexpr std::size_t page_required_size = 0xD4U;

// FUN_005866D0 calls the Postbox page constructor before storing the returned
// page at root + 0xF8. Creating the embedded control from this callsite keeps
// it out of the first-paint path entirely: the button already exists when the
// hidden stock page is made visible.
inline constexpr std::uint32_t page_constructor_rva = 0x00184C04U;
inline constexpr std::uint32_t page_constructor_callsite_rva = 0x00186B29U;
inline constexpr std::array<std::byte, 5> page_constructor_callsite_signature{
    std::byte{0xE8}, std::byte{0xD6}, std::byte{0xE0}, std::byte{0xFF},
    std::byte{0xFF}};

inline constexpr std::uint32_t received_list_offset = 0x84U;
inline constexpr std::uint32_t list_class_pointer_rva = 0x0017B9DCU;
inline constexpr std::uint32_t list_vtable_rva = 0x0017BA28U;
inline constexpr std::size_t list_required_size = 0x98U;

inline constexpr std::uint32_t maximum_visible_parcels = 50U;

} // namespace arcane::contracts::postbox_bulk_delete
