#pragma once

#include <Windows.h>
#include <bcrypt.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <arcane/contracts/transport_contract.hpp>

namespace arcane::agent::transport {

struct session_key_material final {
    std::array<std::byte, 32> client_to_server_key{};
    std::array<std::byte, 32> server_to_client_key{};
    std::array<std::byte, 4> client_to_server_nonce{};
    std::array<std::byte, 4> server_to_client_nonce{};

    session_key_material() noexcept = default;
    session_key_material(const session_key_material&) = delete;
    session_key_material& operator=(const session_key_material&) = delete;
    ~session_key_material() noexcept;
};

class session_aead final {
public:
    session_aead() noexcept = default;
    session_aead(const session_aead&) = delete;
    session_aead& operator=(const session_aead&) = delete;
    ~session_aead() noexcept;

    void reset() noexcept;
    [[nodiscard]] bool initialized() const noexcept;
    [[nodiscard]] std::uint64_t receive_sequence() const noexcept;

    [[nodiscard]] bool seal(
        std::span<const std::byte> plaintext,
        std::span<std::byte> frame,
        std::size_t& frame_size) noexcept;
    [[nodiscard]] bool open(
        std::span<const std::byte> frame,
        std::span<std::byte> plaintext,
        std::size_t& plaintext_size) noexcept;
    [[nodiscard]] bool open_at(
        std::span<const std::byte> frame,
        std::uint64_t& sequence,
        std::span<std::byte> plaintext,
        std::size_t& plaintext_size) const noexcept;

private:
    friend class transport_crypto;

    [[nodiscard]] bool initialize(
        BCRYPT_ALG_HANDLE chacha_algorithm,
        const session_key_material& material) noexcept;
    [[nodiscard]] static bool crypt(
        bool encrypt,
        BCRYPT_KEY_HANDLE key,
        std::span<const std::byte> input,
        std::span<const std::byte, 12> nonce,
        std::span<const std::byte, 10> additional_data,
        std::span<std::byte> output,
        std::span<std::byte, contracts::transport::tag_size> tag) noexcept;

    BCRYPT_KEY_HANDLE send_key_ = nullptr;
    BCRYPT_KEY_HANDLE receive_key_ = nullptr;
    std::array<std::byte, 4> send_nonce_{};
    std::array<std::byte, 4> receive_nonce_{};
    std::uint64_t send_sequence_ = 0;
    std::uint64_t receive_sequence_ = 0;
};

class transport_crypto final {
public:
    transport_crypto() noexcept = default;
    transport_crypto(const transport_crypto&) = delete;
    transport_crypto& operator=(const transport_crypto&) = delete;
    ~transport_crypto() noexcept;

    [[nodiscard]] bool initialize() noexcept;
    void reset() noexcept;
    [[nodiscard]] bool initialized() const noexcept;

    [[nodiscard]] bool derive_session_keys(
        std::span<const std::byte, 32> shared_secret,
        std::span<const std::byte, 32> client_random,
        std::span<const std::byte, 32> server_challenge,
        session_key_material& output) const noexcept;

    [[nodiscard]] bool initialize_session(
        const session_key_material& material,
        session_aead& output) const noexcept;

    [[nodiscard]] bool prepare_client_hello(
        std::span<const std::byte, 32> server_challenge,
        std::span<const std::byte, 64> server_public_xy,
        std::span<std::byte, contracts::transport::client_hello_size> client_hello,
        session_aead& session) const noexcept;

private:
    [[nodiscard]] bool hmac_sha256(
        std::span<const std::byte> key,
        std::span<const std::byte> first,
        std::span<const std::byte> second,
        std::span<const std::byte> third,
        std::span<std::byte, 32> output) const noexcept;
    [[nodiscard]] bool hkdf_expand(
        std::span<const std::byte, 32> pseudorandom_key,
        std::span<const std::byte> information,
        std::span<std::byte> output) const noexcept;

    BCRYPT_ALG_HANDLE rsa_algorithm_ = nullptr;
    BCRYPT_ALG_HANDLE ecdh_algorithm_ = nullptr;
    BCRYPT_ALG_HANDLE hmac_algorithm_ = nullptr;
    BCRYPT_ALG_HANDLE chacha_algorithm_ = nullptr;
    BCRYPT_KEY_HANDLE rsa_public_key_ = nullptr;
};

} // namespace arcane::agent::transport
