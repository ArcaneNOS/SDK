#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::transport {

inline constexpr std::uint32_t send_wrapper_rva = 0x000DAD84U;
inline constexpr std::uint32_t receive_wrapper_rva = 0x000DAD3CU;
inline constexpr std::uint32_t select_wrapper_rva = 0x000DAED0U;

inline constexpr std::array<std::uint32_t, 2> send_call_rvas{
    0x000DADADU,
    0x000DADE3U,
};
inline constexpr std::uint32_t receive_call_rva = 0x000DAD64U;
inline constexpr std::uint32_t select_call_rva = 0x000DAF86U;

inline constexpr std::uint32_t send_thunk_rva = 0x000DAA24U;
inline constexpr std::uint32_t receive_thunk_rva = 0x000DAA14U;
inline constexpr std::uint32_t select_thunk_rva = 0x000DAA1CU;

inline constexpr std::array<std::array<std::byte, 5>, 2> send_call_signatures{{
    {std::byte{0xE8}, std::byte{0x72}, std::byte{0xFC}, std::byte{0xFF}, std::byte{0xFF}},
    {std::byte{0xE8}, std::byte{0x3C}, std::byte{0xFC}, std::byte{0xFF}, std::byte{0xFF}},
}};
inline constexpr std::array<std::byte, 5> receive_call_signature{
    std::byte{0xE8}, std::byte{0xAB}, std::byte{0xFC}, std::byte{0xFF}, std::byte{0xFF}};
inline constexpr std::array<std::byte, 5> select_call_signature{
    std::byte{0xE8}, std::byte{0x91}, std::byte{0xFA}, std::byte{0xFF}, std::byte{0xFF}};

inline constexpr std::array<std::byte, 6> send_thunk_signature{
    std::byte{0xFF}, std::byte{0x25}, std::byte{0xAC},
    std::byte{0xFA}, std::byte{0x91}, std::byte{0x00}};
inline constexpr std::array<std::byte, 6> receive_thunk_signature{
    std::byte{0xFF}, std::byte{0x25}, std::byte{0xB4},
    std::byte{0xFA}, std::byte{0x91}, std::byte{0x00}};
inline constexpr std::array<std::byte, 6> select_thunk_signature{
    std::byte{0xFF}, std::byte{0x25}, std::byte{0xB0},
    std::byte{0xFA}, std::byte{0x91}, std::byte{0x00}};

inline constexpr std::array<std::byte, 4> server_hello_magic{
    std::byte{'A'}, std::byte{'T'}, std::byte{'S'}, std::byte{'1'}};
inline constexpr std::array<std::byte, 4> client_hello_magic{
    std::byte{'A'}, std::byte{'T'}, std::byte{'C'}, std::byte{'1'}};
inline constexpr std::array<std::byte, 4> handshake_ack{
    std::byte{'A'}, std::byte{'T'}, std::byte{'A'}, std::byte{'1'}};

inline constexpr std::size_t challenge_size = 32;
inline constexpr std::size_t public_key_xy_size = 64;
inline constexpr std::size_t server_hello_size = 4 + challenge_size + public_key_xy_size;
inline constexpr std::size_t client_hello_size = 4 + 256;
inline constexpr std::size_t sequence_size = 8;
inline constexpr std::size_t tag_size = 16;
inline constexpr std::size_t minimum_wire_size = sequence_size + tag_size;
inline constexpr std::size_t maximum_plaintext_size = 0xFFFFU - minimum_wire_size;
inline constexpr std::size_t maximum_frame_size = 2 + 0xFFFFU;
inline constexpr std::size_t frame_overhead = 2 + minimum_wire_size;

} // namespace arcane::contracts::transport
