#pragma once

#include <cstddef>
#include <cstdint>

namespace arcane::contracts::battle_pass {

// FUN_005dfa14 stock row loop tail, validated in Ghidra. The hook runs before
// the original INC/CMP/JNZ sequence so it receives ESI=window, EDI=row,
// EBX=visible row index.
inline constexpr std::uint32_t row_render_tail_rva = 0x001E0B00U;
inline constexpr std::size_t visible_row_count = 9U;
// The stock window shows nine rows at once but can scroll across the complete
// server mission list. Keep every parsed mission available for select-id
// lookup, matching the previous SDK implementation.
inline constexpr std::size_t override_catalog_capacity = 64U;
inline constexpr std::uint32_t description_labels_offset = 0x168U;
inline constexpr std::uint32_t progress_labels_offset = 0x1B0U;
inline constexpr std::uint32_t label_text_offset = 0x88U;
inline constexpr std::size_t native_row_size = 0x34U;
inline constexpr std::uint32_t loop_continue_rva = 0x001DFBE8U;
inline constexpr std::uint32_t loop_exit_rva = 0x001E0B0AU;

// Label metadata travels through the existing UI wire record and is consumed
// only by the in-process stock-row override catalog.
inline constexpr std::uint32_t override_metadata_tag = 0xB5000000U;
inline constexpr std::uint32_t override_metadata_mask = 0xFFFF0000U;
inline constexpr std::uint32_t override_select_id_mask = 0x0000FFFFU;

} // namespace arcane::contracts::battle_pass
