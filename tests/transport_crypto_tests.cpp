#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <span>

#include "transport/transport_crypto.hpp"

namespace {

template <std::size_t Size>
bool equals_hex(
    const std::array<std::byte, Size>& value,
    const std::array<unsigned char, Size>& expected) noexcept {
    return std::memcmp(value.data(), expected.data(), Size) == 0;
}

} // namespace

int main() {
    using namespace arcane::agent::transport;

    transport_crypto crypto{};
    if (!crypto.initialize()) {
        std::puts("transport crypto provider initialization failed");
        return 1;
    }

    const std::array<std::byte, 32> shared_secret = [] {
        std::array<std::byte, 32> value{};
        value.fill(std::byte{0x11});
        return value;
    }();
    const std::array<std::byte, 32> client_random = [] {
        std::array<std::byte, 32> value{};
        value.fill(std::byte{0x22});
        return value;
    }();
    const std::array<std::byte, 32> server_challenge = [] {
        std::array<std::byte, 32> value{};
        value.fill(std::byte{0x33});
        return value;
    }();
    session_key_material derived{};
    if (!crypto.derive_session_keys(
            shared_secret, client_random, server_challenge, derived)) {
        std::puts("HKDF derivation failed");
        return 2;
    }
    constexpr std::array<unsigned char, 32> expected_c2s{
        0x66, 0xE0, 0x4A, 0xD8, 0x98, 0xC5, 0xA0, 0xA1,
        0x93, 0xF8, 0x12, 0x13, 0x66, 0xD5, 0xAA, 0x53,
        0x64, 0x50, 0x8C, 0x93, 0xCE, 0x9F, 0x52, 0x0D,
        0x1C, 0xDE, 0xF3, 0x4A, 0x97, 0xF9, 0x68, 0x3D};
    constexpr std::array<unsigned char, 32> expected_s2c{
        0xE2, 0x3C, 0x6F, 0xDA, 0xCB, 0x9C, 0xA8, 0x8E,
        0x6B, 0x3F, 0xF2, 0xE9, 0x71, 0x9E, 0xC2, 0xCD,
        0x9B, 0x6B, 0x76, 0x0D, 0xDA, 0x1F, 0x47, 0x15,
        0x2A, 0xB2, 0x71, 0x1B, 0xCE, 0x65, 0x13, 0xEB};
    constexpr std::array<unsigned char, 4> expected_c2s_nonce{0xB4, 0x6A, 0x48, 0x89};
    constexpr std::array<unsigned char, 4> expected_s2c_nonce{0x7A, 0x9F, 0xBD, 0x24};
    if (!equals_hex(derived.client_to_server_key, expected_c2s) ||
        !equals_hex(derived.server_to_client_key, expected_s2c) ||
        !equals_hex(derived.client_to_server_nonce, expected_c2s_nonce) ||
        !equals_hex(derived.server_to_client_nonce, expected_s2c_nonce)) {
        std::puts("HKDF output does not match the server protocol vector");
        return 3;
    }

    session_key_material known{};
    known.client_to_server_key.fill(std::byte{0x42});
    known.server_to_client_key.fill(std::byte{0x42});
    known.client_to_server_nonce = {
        std::byte{0x10}, std::byte{0x20}, std::byte{0x30}, std::byte{0x40}};
    known.server_to_client_nonce = known.client_to_server_nonce;
    session_aead sender{};
    session_aead receiver{};
    if (!crypto.initialize_session(known, sender) ||
        !crypto.initialize_session(known, receiver)) {
        std::puts("ChaCha20-Poly1305 key initialization failed");
        return 4;
    }

    constexpr std::array<std::byte, 4> plaintext{
        std::byte{'A'}, std::byte{'K'}, std::byte{'A'}, std::byte{'1'}};
    std::array<std::byte, 30> frame{};
    std::size_t frame_size = 0;
    if (!sender.seal(plaintext, frame, frame_size) || frame_size != frame.size()) {
        std::puts("frame seal failed");
        return 5;
    }
    constexpr std::array<unsigned char, 30> expected_frame{
        0x00, 0x1C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0xF1, 0x31, 0x83, 0xF3, 0xA0, 0xC9, 0xE7, 0xBB, 0xD0, 0x9C,
        0x1A, 0xBB, 0x82, 0x4D, 0x54, 0xB8, 0x05, 0xEF, 0xDB, 0x59};
    if (!equals_hex(frame, expected_frame)) {
        std::puts("ChaCha20-Poly1305 wire vector mismatch");
        return 6;
    }

    std::array<std::byte, 4> opened{};
    std::size_t opened_size = 0;
    if (!receiver.open(frame, opened, opened_size) ||
        opened_size != plaintext.size() || opened != plaintext) {
        std::puts("frame open failed");
        return 7;
    }
    if (receiver.open(frame, opened, opened_size)) {
        std::puts("replayed sequence was accepted");
        return 8;
    }

    std::puts("FOCUSED_TRANSPORT_CRYPTO=PASS");
    return 0;
}
