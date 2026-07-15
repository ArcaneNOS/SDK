#include "transport_crypto.hpp"

#include <Windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <limits>
#include <string_view>

#include <arcane/memory/secure_buffer.hpp>

namespace arcane::agent::transport {
namespace {

constexpr std::array<std::byte, 256> rsa_modulus{
    std::byte{0xC0}, std::byte{0x72}, std::byte{0x70}, std::byte{0x62}, std::byte{0x96}, std::byte{0x8B}, std::byte{0xF4}, std::byte{0xC0}, std::byte{0x47}, std::byte{0x47}, std::byte{0x1C}, std::byte{0xCD}, std::byte{0x2D}, std::byte{0x99}, std::byte{0x9B}, std::byte{0xFA},
    std::byte{0xBC}, std::byte{0xC2}, std::byte{0x87}, std::byte{0x76}, std::byte{0x65}, std::byte{0xE4}, std::byte{0x68}, std::byte{0xB9}, std::byte{0x2F}, std::byte{0xA2}, std::byte{0x17}, std::byte{0xCB}, std::byte{0x2D}, std::byte{0x94}, std::byte{0x3A}, std::byte{0x60},
    std::byte{0x8B}, std::byte{0xFC}, std::byte{0xDE}, std::byte{0x5A}, std::byte{0xD6}, std::byte{0xB0}, std::byte{0x1D}, std::byte{0x7C}, std::byte{0x09}, std::byte{0x9E}, std::byte{0xC0}, std::byte{0x69}, std::byte{0x98}, std::byte{0xE9}, std::byte{0xF1}, std::byte{0xAC},
    std::byte{0xA6}, std::byte{0xA5}, std::byte{0x47}, std::byte{0x4A}, std::byte{0x03}, std::byte{0x88}, std::byte{0x98}, std::byte{0xE0}, std::byte{0x5F}, std::byte{0x9A}, std::byte{0xA8}, std::byte{0xDE}, std::byte{0x04}, std::byte{0x9F}, std::byte{0x88}, std::byte{0xA3},
    std::byte{0x57}, std::byte{0x10}, std::byte{0x09}, std::byte{0xDB}, std::byte{0x5D}, std::byte{0x78}, std::byte{0x53}, std::byte{0x79}, std::byte{0x5C}, std::byte{0x92}, std::byte{0x28}, std::byte{0x7F}, std::byte{0x16}, std::byte{0x58}, std::byte{0x02}, std::byte{0xF4},
    std::byte{0xC6}, std::byte{0x35}, std::byte{0x23}, std::byte{0x1E}, std::byte{0x4C}, std::byte{0xB3}, std::byte{0xFD}, std::byte{0x18}, std::byte{0xFF}, std::byte{0x43}, std::byte{0x39}, std::byte{0xD0}, std::byte{0x7C}, std::byte{0x54}, std::byte{0x66}, std::byte{0x00},
    std::byte{0x1E}, std::byte{0xF8}, std::byte{0x5A}, std::byte{0x3B}, std::byte{0xA1}, std::byte{0x6A}, std::byte{0xE3}, std::byte{0x6C}, std::byte{0x57}, std::byte{0x81}, std::byte{0x37}, std::byte{0xAE}, std::byte{0x94}, std::byte{0x40}, std::byte{0xA0}, std::byte{0x2F},
    std::byte{0xE9}, std::byte{0x3F}, std::byte{0xA4}, std::byte{0x88}, std::byte{0x6B}, std::byte{0x0F}, std::byte{0x1B}, std::byte{0x06}, std::byte{0xD0}, std::byte{0x9C}, std::byte{0x7F}, std::byte{0x4C}, std::byte{0xA9}, std::byte{0x25}, std::byte{0x87}, std::byte{0x2C},
    std::byte{0xF9}, std::byte{0xB6}, std::byte{0x83}, std::byte{0x0A}, std::byte{0x7F}, std::byte{0x86}, std::byte{0x88}, std::byte{0x51}, std::byte{0xC3}, std::byte{0x06}, std::byte{0xC3}, std::byte{0x18}, std::byte{0x32}, std::byte{0x40}, std::byte{0x9B}, std::byte{0xEB},
    std::byte{0x6A}, std::byte{0x0E}, std::byte{0x29}, std::byte{0x2A}, std::byte{0x29}, std::byte{0xF7}, std::byte{0x74}, std::byte{0x3F}, std::byte{0xFA}, std::byte{0xB2}, std::byte{0x93}, std::byte{0xA7}, std::byte{0x44}, std::byte{0x00}, std::byte{0x81}, std::byte{0xBD},
    std::byte{0xD9}, std::byte{0xE9}, std::byte{0x61}, std::byte{0xE3}, std::byte{0xAA}, std::byte{0xA7}, std::byte{0x50}, std::byte{0x0D}, std::byte{0x7C}, std::byte{0x03}, std::byte{0x3B}, std::byte{0xA1}, std::byte{0xC9}, std::byte{0x26}, std::byte{0xCA}, std::byte{0xD4},
    std::byte{0xF2}, std::byte{0x93}, std::byte{0x2C}, std::byte{0x9E}, std::byte{0x8D}, std::byte{0xD3}, std::byte{0xF4}, std::byte{0x36}, std::byte{0xB6}, std::byte{0x65}, std::byte{0x9B}, std::byte{0x3F}, std::byte{0xB0}, std::byte{0xAF}, std::byte{0xF6}, std::byte{0x6B},
    std::byte{0xD0}, std::byte{0xA2}, std::byte{0xB7}, std::byte{0xD9}, std::byte{0xE0}, std::byte{0xE7}, std::byte{0xCD}, std::byte{0x1F}, std::byte{0xE8}, std::byte{0x34}, std::byte{0xBF}, std::byte{0x1C}, std::byte{0x03}, std::byte{0xFE}, std::byte{0x70}, std::byte{0xCD},
    std::byte{0x1C}, std::byte{0x65}, std::byte{0x10}, std::byte{0x10}, std::byte{0x23}, std::byte{0x50}, std::byte{0xD6}, std::byte{0x86}, std::byte{0xA4}, std::byte{0x62}, std::byte{0x0F}, std::byte{0x03}, std::byte{0x12}, std::byte{0xBF}, std::byte{0x74}, std::byte{0xAC},
    std::byte{0x33}, std::byte{0x2D}, std::byte{0x4F}, std::byte{0x7D}, std::byte{0xC0}, std::byte{0x5E}, std::byte{0x56}, std::byte{0x91}, std::byte{0xED}, std::byte{0xB0}, std::byte{0xCC}, std::byte{0x95}, std::byte{0x8F}, std::byte{0xFB}, std::byte{0x0F}, std::byte{0x12},
    std::byte{0x45}, std::byte{0xBB}, std::byte{0x7F}, std::byte{0x46}, std::byte{0x6E}, std::byte{0xFE}, std::byte{0x0A}, std::byte{0x29}, std::byte{0x3F}, std::byte{0x3D}, std::byte{0x9A}, std::byte{0x84}, std::byte{0xD5}, std::byte{0x7B}, std::byte{0x55}, std::byte{0x49},
};

constexpr std::array<std::byte, 3> rsa_exponent{
    std::byte{0x01}, std::byte{0x00}, std::byte{0x01}};
constexpr std::string_view hkdf_salt = "ArcaneTransport-v3";
constexpr std::string_view client_to_server_key_info = "arcane-transport-v3/c2s/key";
constexpr std::string_view server_to_client_key_info = "arcane-transport-v3/s2c/key";
constexpr std::string_view client_to_server_nonce_info = "arcane-transport-v3/c2s/nonce";
constexpr std::string_view server_to_client_nonce_info = "arcane-transport-v3/s2c/nonce";

struct scoped_key final {
    BCRYPT_KEY_HANDLE value = nullptr;
    ~scoped_key() noexcept {
        if (value != nullptr) {
            (void)::BCryptDestroyKey(value);
        }
    }
};

struct scoped_hash final {
    BCRYPT_HASH_HANDLE value = nullptr;
    ~scoped_hash() noexcept {
        if (value != nullptr) {
            (void)::BCryptDestroyHash(value);
        }
    }
};

struct scoped_secret final {
    BCRYPT_SECRET_HANDLE value = nullptr;
    ~scoped_secret() noexcept {
        if (value != nullptr) {
            (void)::BCryptDestroySecret(value);
        }
    }
};

[[nodiscard]] bool success(NTSTATUS status) noexcept {
    return status >= 0;
}

[[nodiscard]] std::span<const std::byte> as_bytes(std::string_view value) noexcept {
    return {reinterpret_cast<const std::byte*>(value.data()), value.size()};
}

void write_u16_be(std::byte* output, std::uint16_t value) noexcept {
    output[0] = static_cast<std::byte>((value >> 8U) & 0xFFU);
    output[1] = static_cast<std::byte>(value & 0xFFU);
}

[[nodiscard]] std::uint16_t read_u16_be(const std::byte* input) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(input[0])) << 8U) |
        static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(input[1])));
}

void write_u64_be(std::byte* output, std::uint64_t value) noexcept {
    for (std::size_t index = 0; index < 8; ++index) {
        const unsigned shift = static_cast<unsigned>((7U - index) * 8U);
        output[index] = static_cast<std::byte>((value >> shift) & 0xFFU);
    }
}

[[nodiscard]] std::uint64_t read_u64_be(const std::byte* input) noexcept {
    std::uint64_t value = 0;
    for (std::size_t index = 0; index < 8; ++index) {
        value = (value << 8U) | std::to_integer<std::uint8_t>(input[index]);
    }
    return value;
}

[[nodiscard]] std::uint32_t load_u32_le(const std::byte* input) noexcept {
    return static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(input[0])) |
        (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(input[1])) << 8U) |
        (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(input[2])) << 16U) |
        (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(input[3])) << 24U);
}

void write_u32_le(std::byte* output, std::uint32_t value) noexcept {
    for (std::size_t index = 0; index < 4; ++index) {
        output[index] = static_cast<std::byte>((value >> (index * 8U)) & 0xFFU);
    }
}

void write_u64_le(std::byte* output, std::uint64_t value) noexcept {
    for (std::size_t index = 0; index < 8; ++index) {
        output[index] = static_cast<std::byte>((value >> (index * 8U)) & 0xFFU);
    }
}

void chacha_quarter_round(
    std::uint32_t& a,
    std::uint32_t& b,
    std::uint32_t& c,
    std::uint32_t& d) noexcept {
    a += b;
    d = std::rotl(d ^ a, 16);
    c += d;
    b = std::rotl(b ^ c, 12);
    a += b;
    d = std::rotl(d ^ a, 8);
    c += d;
    b = std::rotl(b ^ c, 7);
}

void chacha20_block(
    std::span<const std::byte, 32> key,
    std::uint32_t counter,
    std::span<const std::byte, 12> nonce,
    std::span<std::byte, 64> output) noexcept {
    std::array<std::uint32_t, 16> initial{
        0x61707865U, 0x3320646EU, 0x79622D32U, 0x6B206574U,
        load_u32_le(key.data()), load_u32_le(key.data() + 4),
        load_u32_le(key.data() + 8), load_u32_le(key.data() + 12),
        load_u32_le(key.data() + 16), load_u32_le(key.data() + 20),
        load_u32_le(key.data() + 24), load_u32_le(key.data() + 28),
        counter, load_u32_le(nonce.data()), load_u32_le(nonce.data() + 4),
        load_u32_le(nonce.data() + 8),
    };
    auto state = initial;
    for (std::size_t round = 0; round < 10; ++round) {
        chacha_quarter_round(state[0], state[4], state[8], state[12]);
        chacha_quarter_round(state[1], state[5], state[9], state[13]);
        chacha_quarter_round(state[2], state[6], state[10], state[14]);
        chacha_quarter_round(state[3], state[7], state[11], state[15]);
        chacha_quarter_round(state[0], state[5], state[10], state[15]);
        chacha_quarter_round(state[1], state[6], state[11], state[12]);
        chacha_quarter_round(state[2], state[7], state[8], state[13]);
        chacha_quarter_round(state[3], state[4], state[9], state[14]);
    }
    for (std::size_t index = 0; index < state.size(); ++index) {
        write_u32_le(output.data() + index * 4, state[index] + initial[index]);
    }
    ::SecureZeroMemory(initial.data(), sizeof(initial));
    ::SecureZeroMemory(state.data(), sizeof(state));
}

void chacha20_xor(
    std::span<const std::byte, 32> key,
    std::uint32_t counter,
    std::span<const std::byte, 12> nonce,
    std::span<const std::byte> input,
    std::span<std::byte> output) noexcept {
    std::array<std::byte, 64> block{};
    std::size_t offset = 0;
    while (offset < input.size()) {
        chacha20_block(key, counter, nonce, block);
        const std::size_t count = (std::min)(block.size(), input.size() - offset);
        for (std::size_t index = 0; index < count; ++index) {
            output[offset + index] = input[offset + index] ^ block[index];
        }
        ++counter;
        offset += count;
    }
    ::SecureZeroMemory(block.data(), block.size());
}

class poly1305 final {
public:
    explicit poly1305(std::span<const std::byte, 32> key) noexcept {
        r0_ = load_u32_le(key.data()) & 0x3FFFFFFU;
        r1_ = (load_u32_le(key.data() + 3) >> 2U) & 0x3FFFF03U;
        r2_ = (load_u32_le(key.data() + 6) >> 4U) & 0x3FFC0FFU;
        r3_ = (load_u32_le(key.data() + 9) >> 6U) & 0x3F03FFFU;
        r4_ = (load_u32_le(key.data() + 12) >> 8U) & 0x00FFFFFU;
        s1_ = r1_ * 5U;
        s2_ = r2_ * 5U;
        s3_ = r3_ * 5U;
        s4_ = r4_ * 5U;
        pad0_ = load_u32_le(key.data() + 16);
        pad1_ = load_u32_le(key.data() + 20);
        pad2_ = load_u32_le(key.data() + 24);
        pad3_ = load_u32_le(key.data() + 28);
    }

    poly1305(const poly1305&) = delete;
    poly1305& operator=(const poly1305&) = delete;

    void update(std::span<const std::byte> input) noexcept {
        if (buffer_size_ != 0) {
            const std::size_t count = (std::min)(buffer_.size() - buffer_size_, input.size());
            std::memcpy(buffer_.data() + buffer_size_, input.data(), count);
            buffer_size_ += count;
            input = input.subspan(count);
            if (buffer_size_ == buffer_.size()) {
                process_block(buffer_.data(), true);
                buffer_size_ = 0;
            }
        }
        while (input.size() >= 16) {
            process_block(input.data(), true);
            input = input.subspan(16);
        }
        if (!input.empty()) {
            std::memcpy(buffer_.data(), input.data(), input.size());
            buffer_size_ = input.size();
        }
    }

    void finish(std::span<std::byte, 16> tag) noexcept {
        if (buffer_size_ != 0) {
            buffer_[buffer_size_] = std::byte{1};
            std::fill(buffer_.begin() + static_cast<std::ptrdiff_t>(buffer_size_ + 1),
                buffer_.end(), std::byte{});
            process_block(buffer_.data(), false);
        }

        std::uint32_t carry = h1_ >> 26U;
        h1_ &= 0x3FFFFFFU;
        h2_ += carry;
        carry = h2_ >> 26U;
        h2_ &= 0x3FFFFFFU;
        h3_ += carry;
        carry = h3_ >> 26U;
        h3_ &= 0x3FFFFFFU;
        h4_ += carry;
        carry = h4_ >> 26U;
        h4_ &= 0x3FFFFFFU;
        h0_ += carry * 5U;
        carry = h0_ >> 26U;
        h0_ &= 0x3FFFFFFU;
        h1_ += carry;

        std::uint32_t g0 = h0_ + 5U;
        carry = g0 >> 26U;
        g0 &= 0x3FFFFFFU;
        std::uint32_t g1 = h1_ + carry;
        carry = g1 >> 26U;
        g1 &= 0x3FFFFFFU;
        std::uint32_t g2 = h2_ + carry;
        carry = g2 >> 26U;
        g2 &= 0x3FFFFFFU;
        std::uint32_t g3 = h3_ + carry;
        carry = g3 >> 26U;
        g3 &= 0x3FFFFFFU;
        std::uint32_t g4 = h4_ + carry - (1U << 26U);
        const std::uint32_t mask = (g4 >> 31U) - 1U;
        const std::uint32_t inverse = ~mask;
        h0_ = (h0_ & inverse) | (g0 & mask);
        h1_ = (h1_ & inverse) | (g1 & mask);
        h2_ = (h2_ & inverse) | (g2 & mask);
        h3_ = (h3_ & inverse) | (g3 & mask);
        h4_ = (h4_ & inverse) | (g4 & mask);

        std::uint64_t value = static_cast<std::uint32_t>(h0_ | (h1_ << 26U));
        value += pad0_;
        write_u32_le(tag.data(), static_cast<std::uint32_t>(value));
        value = static_cast<std::uint32_t>((h1_ >> 6U) | (h2_ << 20U)) +
            static_cast<std::uint64_t>(pad1_) + (value >> 32U);
        write_u32_le(tag.data() + 4, static_cast<std::uint32_t>(value));
        value = static_cast<std::uint32_t>((h2_ >> 12U) | (h3_ << 14U)) +
            static_cast<std::uint64_t>(pad2_) + (value >> 32U);
        write_u32_le(tag.data() + 8, static_cast<std::uint32_t>(value));
        value = static_cast<std::uint32_t>((h3_ >> 18U) | (h4_ << 8U)) +
            static_cast<std::uint64_t>(pad3_) + (value >> 32U);
        write_u32_le(tag.data() + 12, static_cast<std::uint32_t>(value));
        ::SecureZeroMemory(this, sizeof(*this));
    }

private:
    void process_block(const std::byte* input, bool full) noexcept {
        h0_ += load_u32_le(input) & 0x3FFFFFFU;
        h1_ += (load_u32_le(input + 3) >> 2U) & 0x3FFFFFFU;
        h2_ += (load_u32_le(input + 6) >> 4U) & 0x3FFFFFFU;
        h3_ += (load_u32_le(input + 9) >> 6U) & 0x3FFFFFFU;
        h4_ += (load_u32_le(input + 12) >> 8U) | (full ? (1U << 24U) : 0U);

        const std::uint64_t d0 = static_cast<std::uint64_t>(h0_) * r0_ +
            static_cast<std::uint64_t>(h1_) * s4_ +
            static_cast<std::uint64_t>(h2_) * s3_ +
            static_cast<std::uint64_t>(h3_) * s2_ +
            static_cast<std::uint64_t>(h4_) * s1_;
        const std::uint64_t d1 = static_cast<std::uint64_t>(h0_) * r1_ +
            static_cast<std::uint64_t>(h1_) * r0_ +
            static_cast<std::uint64_t>(h2_) * s4_ +
            static_cast<std::uint64_t>(h3_) * s3_ +
            static_cast<std::uint64_t>(h4_) * s2_;
        const std::uint64_t d2 = static_cast<std::uint64_t>(h0_) * r2_ +
            static_cast<std::uint64_t>(h1_) * r1_ +
            static_cast<std::uint64_t>(h2_) * r0_ +
            static_cast<std::uint64_t>(h3_) * s4_ +
            static_cast<std::uint64_t>(h4_) * s3_;
        const std::uint64_t d3 = static_cast<std::uint64_t>(h0_) * r3_ +
            static_cast<std::uint64_t>(h1_) * r2_ +
            static_cast<std::uint64_t>(h2_) * r1_ +
            static_cast<std::uint64_t>(h3_) * r0_ +
            static_cast<std::uint64_t>(h4_) * s4_;
        const std::uint64_t d4 = static_cast<std::uint64_t>(h0_) * r4_ +
            static_cast<std::uint64_t>(h1_) * r3_ +
            static_cast<std::uint64_t>(h2_) * r2_ +
            static_cast<std::uint64_t>(h3_) * r1_ +
            static_cast<std::uint64_t>(h4_) * r0_;

        std::uint32_t carry = static_cast<std::uint32_t>(d0 >> 26U);
        h0_ = static_cast<std::uint32_t>(d0) & 0x3FFFFFFU;
        std::uint64_t value = d1 + carry;
        carry = static_cast<std::uint32_t>(value >> 26U);
        h1_ = static_cast<std::uint32_t>(value) & 0x3FFFFFFU;
        value = d2 + carry;
        carry = static_cast<std::uint32_t>(value >> 26U);
        h2_ = static_cast<std::uint32_t>(value) & 0x3FFFFFFU;
        value = d3 + carry;
        carry = static_cast<std::uint32_t>(value >> 26U);
        h3_ = static_cast<std::uint32_t>(value) & 0x3FFFFFFU;
        value = d4 + carry;
        carry = static_cast<std::uint32_t>(value >> 26U);
        h4_ = static_cast<std::uint32_t>(value) & 0x3FFFFFFU;
        h0_ += carry * 5U;
        carry = h0_ >> 26U;
        h0_ &= 0x3FFFFFFU;
        h1_ += carry;
    }

    std::uint32_t r0_ = 0, r1_ = 0, r2_ = 0, r3_ = 0, r4_ = 0;
    std::uint32_t s1_ = 0, s2_ = 0, s3_ = 0, s4_ = 0;
    std::uint32_t h0_ = 0, h1_ = 0, h2_ = 0, h3_ = 0, h4_ = 0;
    std::uint32_t pad0_ = 0, pad1_ = 0, pad2_ = 0, pad3_ = 0;
    std::array<std::byte, 16> buffer_{};
    std::size_t buffer_size_ = 0;
};

void poly1305_tag(
    std::span<const std::byte, 32> one_time_key,
    std::span<const std::byte> additional_data,
    std::span<const std::byte> ciphertext,
    std::span<std::byte, 16> tag) noexcept {
    poly1305 authenticator(one_time_key);
    constexpr std::array<std::byte, 16> padding{};
    authenticator.update(additional_data);
    if (additional_data.size() % 16 != 0) {
        authenticator.update(std::span(padding).first(16 - additional_data.size() % 16));
    }
    authenticator.update(ciphertext);
    if (ciphertext.size() % 16 != 0) {
        authenticator.update(std::span(padding).first(16 - ciphertext.size() % 16));
    }
    std::array<std::byte, 16> lengths{};
    write_u64_le(lengths.data(), additional_data.size());
    write_u64_le(lengths.data() + 8, ciphertext.size());
    authenticator.update(lengths);
    authenticator.finish(tag);
    ::SecureZeroMemory(lengths.data(), lengths.size());
}

[[nodiscard]] bool constant_time_equal(
    std::span<const std::byte, 16> left,
    std::span<const std::byte, 16> right) noexcept {
    std::uint8_t difference = 0;
    for (std::size_t index = 0; index < left.size(); ++index) {
        difference |= std::to_integer<std::uint8_t>(left[index] ^ right[index]);
    }
    return difference == 0;
}

} // namespace

session_key_material::~session_key_material() noexcept {
    ::SecureZeroMemory(client_to_server_key.data(), client_to_server_key.size());
    ::SecureZeroMemory(server_to_client_key.data(), server_to_client_key.size());
    ::SecureZeroMemory(client_to_server_nonce.data(), client_to_server_nonce.size());
    ::SecureZeroMemory(server_to_client_nonce.data(), server_to_client_nonce.size());
}

session_aead::~session_aead() noexcept {
    reset();
}

void session_aead::reset() noexcept {
    ::SecureZeroMemory(send_key_.data(), send_key_.size());
    ::SecureZeroMemory(receive_key_.data(), receive_key_.size());
    ::SecureZeroMemory(send_nonce_.data(), send_nonce_.size());
    ::SecureZeroMemory(receive_nonce_.data(), receive_nonce_.size());
    send_sequence_ = 0;
    receive_sequence_ = 0;
    keys_initialized_ = false;
}

bool session_aead::initialized() const noexcept {
    return keys_initialized_;
}

std::uint64_t session_aead::receive_sequence() const noexcept {
    return receive_sequence_;
}

bool session_aead::initialize(
    const session_key_material& material) noexcept {
    reset();
    send_key_ = material.client_to_server_key;
    receive_key_ = material.server_to_client_key;
    send_nonce_ = material.client_to_server_nonce;
    receive_nonce_ = material.server_to_client_nonce;
    keys_initialized_ = true;
    return true;
}

bool session_aead::crypt(
    bool encrypt,
    std::span<const std::byte, 32> key,
    std::span<const std::byte> input,
    std::span<const std::byte, 12> nonce,
    std::span<const std::byte, 10> additional_data,
    std::span<std::byte> output,
    std::span<std::byte, contracts::transport::tag_size> tag) noexcept {
    if (output.size() < input.size()) {
        return false;
    }
    std::array<std::byte, 64> first_block{};
    chacha20_block(key, 0, nonce, first_block);
    const auto one_time_key = std::span<const std::byte, 32>(first_block.data(), 32);
    if (encrypt) {
        chacha20_xor(key, 1, nonce, input, output.first(input.size()));
        poly1305_tag(one_time_key, additional_data, output.first(input.size()), tag);
        ::SecureZeroMemory(first_block.data(), first_block.size());
        return true;
    }
    std::array<std::byte, 16> expected{};
    poly1305_tag(one_time_key, additional_data, input, expected);
    const bool authenticated = constant_time_equal(tag, expected);
    ::SecureZeroMemory(first_block.data(), first_block.size());
    ::SecureZeroMemory(expected.data(), expected.size());
    if (!authenticated) {
        return false;
    }
    chacha20_xor(key, 1, nonce, input, output.first(input.size()));
    return true;
}

bool session_aead::seal(
    std::span<const std::byte> plaintext,
    std::span<std::byte> frame,
    std::size_t& frame_size) noexcept {
    frame_size = 0;
    if (!initialized() || plaintext.size() > contracts::transport::maximum_plaintext_size ||
        frame.size() < plaintext.size() + contracts::transport::frame_overhead ||
        send_sequence_ == std::numeric_limits<std::uint64_t>::max()) {
        return false;
    }

    const auto wire_size = static_cast<std::uint16_t>(
        contracts::transport::minimum_wire_size + plaintext.size());
    write_u16_be(frame.data(), wire_size);
    write_u64_be(frame.data() + 2, send_sequence_);

    std::array<std::byte, 12> nonce{};
    std::memcpy(nonce.data(), send_nonce_.data(), send_nonce_.size());
    write_u64_be(nonce.data() + send_nonce_.size(), send_sequence_);
    std::array<std::byte, 10> additional_data{};
    std::memcpy(additional_data.data(), frame.data(), additional_data.size());

    const std::size_t tag_offset = 10 + plaintext.size();
    const bool encrypted = crypt(
        true,
        send_key_,
        plaintext,
        nonce,
        additional_data,
        frame.subspan(10, plaintext.size()),
        std::span<std::byte, contracts::transport::tag_size>(
            frame.data() + tag_offset,
            contracts::transport::tag_size));
    ::SecureZeroMemory(nonce.data(), nonce.size());
    if (!encrypted) {
        return false;
    }
    ++send_sequence_;
    frame_size = 2 + wire_size;
    return true;
}

bool session_aead::open(
    std::span<const std::byte> frame,
    std::span<std::byte> plaintext,
    std::size_t& plaintext_size) noexcept {
    std::uint64_t sequence = receive_sequence_;
    if (!open_at(frame, sequence, plaintext, plaintext_size)) {
        return false;
    }
    receive_sequence_ = sequence;
    return true;
}

bool session_aead::open_at(
    std::span<const std::byte> frame,
    std::uint64_t& sequence,
    std::span<std::byte> plaintext,
    std::size_t& plaintext_size) const noexcept {
    plaintext_size = 0;
    if (!initialized() || frame.size() < 2 + contracts::transport::minimum_wire_size ||
        sequence == std::numeric_limits<std::uint64_t>::max()) {
        return false;
    }
    const std::size_t wire_size = read_u16_be(frame.data());
    if (wire_size < contracts::transport::minimum_wire_size ||
        frame.size() != wire_size + 2 || read_u64_be(frame.data() + 2) != sequence) {
        return false;
    }
    const std::size_t ciphertext_size = wire_size - contracts::transport::minimum_wire_size;
    if (plaintext.size() < ciphertext_size) {
        return false;
    }

    std::array<std::byte, 12> nonce{};
    std::memcpy(nonce.data(), receive_nonce_.data(), receive_nonce_.size());
    write_u64_be(nonce.data() + receive_nonce_.size(), sequence);
    std::array<std::byte, 10> additional_data{};
    std::memcpy(additional_data.data(), frame.data(), additional_data.size());
    std::array<std::byte, contracts::transport::tag_size> tag{};
    std::memcpy(tag.data(), frame.data() + 10 + ciphertext_size, tag.size());

    const bool decrypted = crypt(
        false,
        receive_key_,
        frame.subspan(10, ciphertext_size),
        nonce,
        additional_data,
        plaintext.first(ciphertext_size),
        tag);
    ::SecureZeroMemory(nonce.data(), nonce.size());
    ::SecureZeroMemory(tag.data(), tag.size());
    if (!decrypted) {
        if (ciphertext_size != 0) {
            ::SecureZeroMemory(plaintext.data(), ciphertext_size);
        }
        return false;
    }
    ++sequence;
    plaintext_size = ciphertext_size;
    return true;
}

transport_crypto::~transport_crypto() noexcept {
    reset();
}

bool transport_crypto::initialize() noexcept {
    if (initialized()) {
        return true;
    }
    reset();
    if (!success(::BCryptOpenAlgorithmProvider(
            &rsa_algorithm_, BCRYPT_RSA_ALGORITHM, nullptr, 0)) ||
        !success(::BCryptOpenAlgorithmProvider(
            &ecdh_algorithm_, BCRYPT_ECDH_P256_ALGORITHM, nullptr, 0)) ||
        !success(::BCryptOpenAlgorithmProvider(
            &hmac_algorithm_, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG))) {
        reset();
        return false;
    }

    constexpr std::size_t header_size = sizeof(BCRYPT_RSAKEY_BLOB);
    std::array<std::byte, header_size + rsa_exponent.size() + rsa_modulus.size()> blob{};
    auto* header = reinterpret_cast<BCRYPT_RSAKEY_BLOB*>(blob.data());
    header->Magic = BCRYPT_RSAPUBLIC_MAGIC;
    header->BitLength = 2048;
    header->cbPublicExp = static_cast<ULONG>(rsa_exponent.size());
    header->cbModulus = static_cast<ULONG>(rsa_modulus.size());
    header->cbPrime1 = 0;
    header->cbPrime2 = 0;
    std::memcpy(blob.data() + header_size, rsa_exponent.data(), rsa_exponent.size());
    std::memcpy(
        blob.data() + header_size + rsa_exponent.size(),
        rsa_modulus.data(),
        rsa_modulus.size());
    const NTSTATUS import_status = ::BCryptImportKeyPair(
        rsa_algorithm_,
        nullptr,
        BCRYPT_RSAPUBLIC_BLOB,
        &rsa_public_key_,
        reinterpret_cast<PUCHAR>(blob.data()),
        static_cast<ULONG>(blob.size()),
        0);
    ::SecureZeroMemory(blob.data(), blob.size());
    if (!success(import_status)) {
        reset();
        return false;
    }
    return true;
}

void transport_crypto::reset() noexcept {
    if (rsa_public_key_ != nullptr) {
        (void)::BCryptDestroyKey(rsa_public_key_);
        rsa_public_key_ = nullptr;
    }
    if (hmac_algorithm_ != nullptr) {
        (void)::BCryptCloseAlgorithmProvider(hmac_algorithm_, 0);
        hmac_algorithm_ = nullptr;
    }
    if (ecdh_algorithm_ != nullptr) {
        (void)::BCryptCloseAlgorithmProvider(ecdh_algorithm_, 0);
        ecdh_algorithm_ = nullptr;
    }
    if (rsa_algorithm_ != nullptr) {
        (void)::BCryptCloseAlgorithmProvider(rsa_algorithm_, 0);
        rsa_algorithm_ = nullptr;
    }
}

bool transport_crypto::initialized() const noexcept {
    return rsa_algorithm_ != nullptr && ecdh_algorithm_ != nullptr &&
        hmac_algorithm_ != nullptr && rsa_public_key_ != nullptr;
}

bool transport_crypto::hmac_sha256(
    std::span<const std::byte> key,
    std::span<const std::byte> first,
    std::span<const std::byte> second,
    std::span<const std::byte> third,
    std::span<std::byte, 32> output) const noexcept {
    if (hmac_algorithm_ == nullptr || key.size() > std::numeric_limits<ULONG>::max()) {
        return false;
    }
    scoped_hash hash{};
    if (!success(::BCryptCreateHash(
            hmac_algorithm_,
            &hash.value,
            nullptr,
            0,
            reinterpret_cast<PUCHAR>(const_cast<std::byte*>(key.data())),
            static_cast<ULONG>(key.size()),
            0))) {
        return false;
    }
    const auto append = [&](std::span<const std::byte> bytes) noexcept {
        return bytes.empty() ||
            (bytes.size() <= std::numeric_limits<ULONG>::max() &&
             success(::BCryptHashData(
                hash.value,
                reinterpret_cast<PUCHAR>(const_cast<std::byte*>(bytes.data())),
                static_cast<ULONG>(bytes.size()),
                0)));
    };
    return append(first) && append(second) && append(third) &&
        success(::BCryptFinishHash(
            hash.value,
            reinterpret_cast<PUCHAR>(output.data()),
            static_cast<ULONG>(output.size()),
            0));
}

bool transport_crypto::hkdf_expand(
    std::span<const std::byte, 32> pseudorandom_key,
    std::span<const std::byte> information,
    std::span<std::byte> output) const noexcept {
    if (output.empty() || output.size() > 32) {
        return false;
    }
    memory::secure_buffer<32> block{};
    const std::array<std::byte, 1> counter{std::byte{1}};
    if (!hmac_sha256(
            pseudorandom_key,
            information,
            counter,
            {},
            block.bytes())) {
        return false;
    }
    std::memcpy(output.data(), block.bytes().data(), output.size());
    return true;
}

bool transport_crypto::derive_session_keys(
    std::span<const std::byte, 32> shared_secret,
    std::span<const std::byte, 32> client_random,
    std::span<const std::byte, 32> server_challenge,
    session_key_material& output) const noexcept {
    if (!initialized()) {
        return false;
    }
    memory::secure_buffer<96> input_key_material{};
    std::memcpy(input_key_material.bytes().data(), shared_secret.data(), shared_secret.size());
    std::memcpy(input_key_material.bytes().data() + 32, client_random.data(), client_random.size());
    std::memcpy(
        input_key_material.bytes().data() + 64,
        server_challenge.data(),
        server_challenge.size());
    memory::secure_buffer<32> pseudorandom_key{};
    if (!hmac_sha256(
            as_bytes(hkdf_salt),
            input_key_material.bytes(),
            {},
            {},
            pseudorandom_key.bytes())) {
        return false;
    }
    const auto key = std::span<const std::byte, 32>(pseudorandom_key.bytes());
    return hkdf_expand(key, as_bytes(client_to_server_key_info), output.client_to_server_key) &&
        hkdf_expand(key, as_bytes(server_to_client_key_info), output.server_to_client_key) &&
        hkdf_expand(key, as_bytes(client_to_server_nonce_info), output.client_to_server_nonce) &&
        hkdf_expand(key, as_bytes(server_to_client_nonce_info), output.server_to_client_nonce);
}

bool transport_crypto::initialize_session(
    const session_key_material& material,
    session_aead& output) const noexcept {
    return initialized() && output.initialize(material);
}

bool transport_crypto::prepare_client_hello(
    std::span<const std::byte, 32> server_challenge,
    std::span<const std::byte, 64> server_public_xy,
    std::span<std::byte, contracts::transport::client_hello_size> client_hello,
    session_aead& session) const noexcept {
    if (!initialized()) {
        return false;
    }
    std::fill(client_hello.begin(), client_hello.end(), std::byte{});

    memory::secure_buffer<32> client_random{};
    if (!success(::BCryptGenRandom(
            nullptr,
            reinterpret_cast<PUCHAR>(client_random.bytes().data()),
            static_cast<ULONG>(client_random.bytes().size()),
            BCRYPT_USE_SYSTEM_PREFERRED_RNG))) {
        return false;
    }

    scoped_key client_private{};
    if (!success(::BCryptGenerateKeyPair(
            ecdh_algorithm_, &client_private.value, 256, 0)) ||
        !success(::BCryptFinalizeKeyPair(client_private.value, 0))) {
        return false;
    }

    std::array<std::byte, sizeof(BCRYPT_ECCKEY_BLOB) + 64> client_public_blob{};
    ULONG public_blob_size = 0;
    if (!success(::BCryptExportKey(
            client_private.value,
            nullptr,
            BCRYPT_ECCPUBLIC_BLOB,
            reinterpret_cast<PUCHAR>(client_public_blob.data()),
            static_cast<ULONG>(client_public_blob.size()),
            &public_blob_size,
            0)) || public_blob_size != client_public_blob.size()) {
        return false;
    }
    const auto* client_header =
        reinterpret_cast<const BCRYPT_ECCKEY_BLOB*>(client_public_blob.data());
    if (client_header->dwMagic != BCRYPT_ECDH_PUBLIC_P256_MAGIC ||
        client_header->cbKey != 32) {
        return false;
    }

    std::array<std::byte, sizeof(BCRYPT_ECCKEY_BLOB) + 64> server_public_blob{};
    auto* server_header = reinterpret_cast<BCRYPT_ECCKEY_BLOB*>(server_public_blob.data());
    server_header->dwMagic = BCRYPT_ECDH_PUBLIC_P256_MAGIC;
    server_header->cbKey = 32;
    std::memcpy(
        server_public_blob.data() + sizeof(BCRYPT_ECCKEY_BLOB),
        server_public_xy.data(),
        server_public_xy.size());
    scoped_key server_public{};
    if (!success(::BCryptImportKeyPair(
            ecdh_algorithm_,
            nullptr,
            BCRYPT_ECCPUBLIC_BLOB,
            &server_public.value,
            reinterpret_cast<PUCHAR>(server_public_blob.data()),
            static_cast<ULONG>(server_public_blob.size()),
            0))) {
        return false;
    }

    scoped_secret agreement{};
    if (!success(::BCryptSecretAgreement(
            client_private.value, server_public.value, &agreement.value, 0))) {
        return false;
    }
    BCryptBuffer hash_buffer{};
    hash_buffer.BufferType = KDF_HASH_ALGORITHM;
    hash_buffer.cbBuffer = sizeof(BCRYPT_SHA256_ALGORITHM);
    hash_buffer.pvBuffer = const_cast<wchar_t*>(BCRYPT_SHA256_ALGORITHM);
    BCryptBufferDesc parameters{};
    parameters.ulVersion = BCRYPTBUFFER_VERSION;
    parameters.cBuffers = 1;
    parameters.pBuffers = &hash_buffer;
    memory::secure_buffer<32> shared_secret{};
    ULONG shared_size = 0;
    if (!success(::BCryptDeriveKey(
            agreement.value,
            BCRYPT_KDF_HASH,
            &parameters,
            reinterpret_cast<PUCHAR>(shared_secret.bytes().data()),
            static_cast<ULONG>(shared_secret.bytes().size()),
            &shared_size,
            0)) || shared_size != shared_secret.bytes().size()) {
        return false;
    }

    memory::secure_buffer<128> payload{};
    std::memcpy(payload.bytes().data(), client_random.bytes().data(), 32);
    std::memcpy(payload.bytes().data() + 32, server_challenge.data(), 32);
    std::memcpy(
        payload.bytes().data() + 64,
        client_public_blob.data() + sizeof(BCRYPT_ECCKEY_BLOB),
        64);
    BCRYPT_OAEP_PADDING_INFO padding{};
    padding.pszAlgId = BCRYPT_SHA256_ALGORITHM;
    ULONG ciphertext_size = 0;
    std::memcpy(
        client_hello.data(),
        contracts::transport::client_hello_magic.data(),
        contracts::transport::client_hello_magic.size());
    if (!success(::BCryptEncrypt(
            rsa_public_key_,
            reinterpret_cast<PUCHAR>(payload.bytes().data()),
            static_cast<ULONG>(payload.bytes().size()),
            &padding,
            nullptr,
            0,
            reinterpret_cast<PUCHAR>(client_hello.data() + 4),
            256,
            &ciphertext_size,
            BCRYPT_PAD_OAEP)) || ciphertext_size != 256) {
        std::fill(client_hello.begin(), client_hello.end(), std::byte{});
        return false;
    }

    session_key_material material{};
    if (!derive_session_keys(
            shared_secret.bytes(),
            client_random.bytes(),
            server_challenge,
            material) || !initialize_session(material, session)) {
        std::fill(client_hello.begin(), client_hello.end(), std::byte{});
        return false;
    }
    return true;
}

} // namespace arcane::agent::transport
