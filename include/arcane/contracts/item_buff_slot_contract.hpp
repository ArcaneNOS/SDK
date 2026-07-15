#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::item_buff_slots {

// Exact starts of the fifteen decoded `cmp esi, 5` instructions used by the
// item-buff packet parser and every stock item-information render branch in
// Arcane.exe 0.9.3.3252. The feature is only useful when the complete group is
// changed together, so V2 applies it as one reversible transaction.
inline constexpr std::array<std::uint32_t, 15> comparison_rvas{
    0x000D25C2U,
    0x0034FA7EU, 0x0034FADCU, 0x003510C6U, 0x00351127U,
    0x00351B49U, 0x00351BAAU, 0x00352E77U, 0x00353A82U,
    0x0035451AU, 0x00354C61U, 0x0035606CU, 0x00356587U,
    0x003586A2U, 0x003589BDU,
};

inline constexpr std::array<std::byte, 3> stock_comparison{
    std::byte{0x83}, std::byte{0xFE}, std::byte{0x05}};
inline constexpr std::array<std::byte, 3> six_slot_comparison{
    std::byte{0x83}, std::byte{0xFE}, std::byte{0x06}};

} // namespace arcane::contracts::item_buff_slots
