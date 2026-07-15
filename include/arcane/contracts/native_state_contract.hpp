#pragma once

#include <cstdint>

namespace arcane::contracts::native_state {

// Exact instruction boundaries from Arcane.exe 0.9.3.3252, verified in Ghidra.
inline constexpr std::uint32_t fog_reference_rva = 0x0019D1ABU;       // A1 <global>
inline constexpr std::uint32_t fog_global_rva = 0x0038D7ECU;
inline constexpr std::uint32_t object_reference_rva = 0x0019BF50U;    // A1 <global>
inline constexpr std::uint32_t object_global_rva = 0x0038C1E4U;
inline constexpr std::uint32_t channel_reference_rva = 0x003274F1U;   // 8B 15 <global>
inline constexpr std::uint32_t channel_global_rva = 0x0038ED1CU;

inline constexpr std::uint32_t fog_blue_offset = 0x00U;
inline constexpr std::uint32_t fog_green_offset = 0x01U;
inline constexpr std::uint32_t fog_red_offset = 0x02U;
inline constexpr std::uint32_t fog_intensity_one_offset = 0x08U;
inline constexpr std::uint32_t fog_intensity_two_offset = 0x0CU;

inline constexpr std::uint32_t object_red_offset = 0x04U;
inline constexpr std::uint32_t object_green_offset = 0x08U;
inline constexpr std::uint32_t object_blue_offset = 0x0CU;
inline constexpr std::uint32_t object_red_delta_offset = 0x24U;
inline constexpr std::uint32_t object_green_delta_offset = 0x28U;
inline constexpr std::uint32_t object_blue_delta_offset = 0x2CU;

// TPlayerObjManager is constructed at 0x56EF3B and stored at 0x91DDA4.
// Both absolute operands are validated after relocation before the global is
// read, then the live instance vtable and full 0xB8 layout are checked.
inline constexpr std::uint32_t player_class_load_rva = 0x0016EF3BU;  // A1 <class ref>
inline constexpr std::uint32_t player_class_reference_rva = 0x0015E2A8U;
inline constexpr std::uint32_t player_vtable_rva = 0x0015E2F4U;
inline constexpr std::uint32_t player_store_rva = 0x0016EF45U;       // A3 <global>
inline constexpr std::uint32_t player_global_rva = 0x0051DDA4U;
inline constexpr std::uint32_t player_manager_size = 0xB8U;
inline constexpr std::uint32_t player_character_id_offset = 0x24U;

} // namespace arcane::contracts::native_state
