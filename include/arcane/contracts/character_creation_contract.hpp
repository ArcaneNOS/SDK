#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::character_creation {

// Arcane.exe 0.9.3.3252. The two legacy manifest RVAs for requirement code
// were stale by 0xC00. These corrected RVAs are the unique exact windows in
// the target PE and decode to complete x86 instructions.
inline constexpr std::uint32_t constructor_requirement_rva = 0x00370EDAU;
inline constexpr std::uint32_t selection_requirement_rva = 0x00371898U;
inline constexpr std::uint32_t special_class_branch_rva = 0x0037131EU;

inline constexpr std::array<std::uint32_t, 4> badge_literal_rvas{
    0x00370E24U, 0x00370E34U, 0x00371470U, 0x00371480U};
inline constexpr std::array<char16_t, 6> level_80{u'L', u'v', u'.', u'8', u'0', u'\0'};
inline constexpr std::array<char16_t, 6> level_81{u'L', u'v', u'.', u'8', u'1', u'\0'};
inline constexpr std::array<char16_t, 6> level_56{u'L', u'v', u'.', u'5', u'6', u'\0'};

inline constexpr std::array<std::byte, 24> constructor_stock{
    std::byte{0x6A}, std::byte{0x01}, std::byte{0x6A}, std::byte{0x00},
    std::byte{0x6A}, std::byte{0x00}, std::byte{0x8D}, std::byte{0x45},
    std::byte{0xF8}, std::byte{0x50}, std::byte{0xC7}, std::byte{0x45},
    std::byte{0xF0}, std::byte{0x50}, std::byte{0x00}, std::byte{0x00},
    std::byte{0x00}, std::byte{0xC6}, std::byte{0x45}, std::byte{0xF4},
    std::byte{0x00}, std::byte{0x8D}, std::byte{0x55}, std::byte{0xF0}};
inline constexpr std::array<std::byte, 24> constructor_sdk{
    std::byte{0x6A}, std::byte{0x01}, std::byte{0x6A}, std::byte{0x00},
    std::byte{0x6A}, std::byte{0x00}, std::byte{0x8D}, std::byte{0x45},
    std::byte{0xF8}, std::byte{0x50}, std::byte{0xC7}, std::byte{0x45},
    std::byte{0xF0}, std::byte{0x38}, std::byte{0x00}, std::byte{0x00},
    std::byte{0x00}, std::byte{0xC6}, std::byte{0x45}, std::byte{0xF4},
    std::byte{0x00}, std::byte{0x8D}, std::byte{0x55}, std::byte{0xF0}};

inline constexpr std::array<std::byte, 38> selection_stock{
    std::byte{0xC7}, std::byte{0x45}, std::byte{0xFC}, std::byte{0x38},
    std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0xC7},
    std::byte{0x45}, std::byte{0xF8}, std::byte{0x51}, std::byte{0x00},
    std::byte{0x00}, std::byte{0x00}, std::byte{0xA1}, std::byte{0x54},
    std::byte{0xD8}, std::byte{0x78}, std::byte{0x00}, std::byte{0x83},
    std::byte{0x38}, std::byte{0x01}, std::byte{0x75}, std::byte{0x0E},
    std::byte{0xC7}, std::byte{0x45}, std::byte{0xFC}, std::byte{0x50},
    std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0xC7},
    std::byte{0x45}, std::byte{0xF8}, std::byte{0x50}, std::byte{0x00},
    std::byte{0x00}, std::byte{0x00}};
inline constexpr std::array<std::byte, 38> selection_sdk{
    std::byte{0xC7}, std::byte{0x45}, std::byte{0xFC}, std::byte{0x38},
    std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0xC7},
    std::byte{0x45}, std::byte{0xF8}, std::byte{0x38}, std::byte{0x00},
    std::byte{0x00}, std::byte{0x00}, std::byte{0xA1}, std::byte{0x54},
    std::byte{0xD8}, std::byte{0x78}, std::byte{0x00}, std::byte{0x83},
    std::byte{0x38}, std::byte{0x01}, std::byte{0x75}, std::byte{0x0E},
    std::byte{0xC7}, std::byte{0x45}, std::byte{0xFC}, std::byte{0x38},
    std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0xC7},
    std::byte{0x45}, std::byte{0xF8}, std::byte{0x38}, std::byte{0x00},
    std::byte{0x00}, std::byte{0x00}};

inline constexpr std::array<std::byte, 9> special_class_stock{
    std::byte{0x80}, std::byte{0xBE}, std::byte{0x6C}, std::byte{0x01},
    std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x74},
    std::byte{0x67}};
inline constexpr std::array<std::byte, 9> special_class_sdk{
    std::byte{0x80}, std::byte{0xBE}, std::byte{0x6C}, std::byte{0x01},
    std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x90},
    std::byte{0x90}};

} // namespace arcane::contracts::character_creation
