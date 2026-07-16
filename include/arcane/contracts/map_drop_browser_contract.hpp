#pragma once

#include <cstddef>
#include <cstdint>

namespace arcane::contracts::map_drop_browser {

// Arcane.exe 0.9.3.3252. Ghidra xrefs FUN_00571D28 to the minimap root
// class at 0x005931AC; the live dump confirms the title label is its direct
// TLBSLabel child (0x0049DFBC), separate from the MAP and expand buttons.
inline constexpr std::uint32_t minimap_global_rva = 0x0051DF14U;
inline constexpr std::uint32_t minimap_vtable_rva = 0x001931ACU;
inline constexpr std::uint32_t map_name_label_vtable_rva = 0x0009DFBCU;
inline constexpr std::size_t minimap_required_size = 0x164U;
inline constexpr std::size_t map_name_label_required_size = 0x8CU;
inline constexpr std::size_t maximum_minimap_children = 64U;

} // namespace arcane::contracts::map_drop_browser
