#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::wing_override {

inline constexpr std::uint32_t pre_resolve_rva = 0x001A55A7U;
inline constexpr std::uint32_t jump_table_rva = 0x001A55B9U;
inline constexpr std::uint32_t out_of_range_rva = 0x001A7A73U;
inline constexpr std::uint32_t success_rva = 0x001A7B8DU;
inline constexpr std::uint32_t stock_style_max = 0x37U;

inline constexpr std::array<std::byte, 18> pre_resolve_signature{
    std::byte{0x8B}, std::byte{0xD0}, std::byte{0x83}, std::byte{0xFA},
    std::byte{0x37}, std::byte{0x0F}, std::byte{0x87}, std::byte{0xC1},
    std::byte{0x24}, std::byte{0x00}, std::byte{0x00}, std::byte{0xFF},
    std::byte{0x24}, std::byte{0x95}, std::byte{0xB9}, std::byte{0x55},
    std::byte{0x5A}, std::byte{0x00}};

inline constexpr std::int32_t blue_iced_onyx_style = 101;
inline constexpr std::array<std::int32_t, 20> blue_iced_onyx_by_level{
    7000, 7000, 7001, 7001, 7002,
    7002, 7003, 7003, 7004, 7004,
    7005, 7006, 7007, 7008, 7009,
    7009, 7009, 7009, 7009, 7009,
};

} // namespace arcane::contracts::wing_override
