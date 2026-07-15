#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::delphi {

struct runtime_function_contract final {
    std::uint32_t rva;
    const char* ghidra_name;
    const char* purpose;
    std::array<std::byte, 9> entry_signature;
    std::size_t signature_size;
};

// Verified in Arcane.exe 0.9.3.3252 with Ghidra and local PE bytes.
inline constexpr runtime_function_contract ansi_from_pchar_len{
    0x00005308U,
    "FUN_00405308",
    "Delphi AnsiString allocation/copy using the client memory manager",
    {std::byte{0x53}, std::byte{0x56}, std::byte{0x57}, std::byte{0x89}, std::byte{0xC3},
     std::byte{0x89}, std::byte{0xD6}, std::byte{0x89}, std::byte{0xCF}},
    9};

inline constexpr runtime_function_contract ansi_clear{
    0x00005218U,
    "FUN_00405218",
    "Delphi AnsiString release using the client memory manager",
    {std::byte{0x8B}, std::byte{0x10}, std::byte{0x85}, std::byte{0xD2}, std::byte{0x74},
     std::byte{0x1C}, std::byte{0xC7}, std::byte{0x00}, std::byte{0x00}},
    9};

} // namespace arcane::contracts::delphi
