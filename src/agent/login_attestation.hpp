#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace arcane::agent {

inline constexpr std::size_t login_field_count = 8;
inline constexpr std::size_t machine_tag_hex_size = 16;
inline constexpr std::size_t attestation_proof_hex_size = 16;
inline constexpr std::size_t packed_attestation_hex_size =
    machine_tag_hex_size + attestation_proof_hex_size;

class login_attestation final {
public:
    [[nodiscard]] static bool create_packed(
        const std::array<std::string_view, login_field_count>& fields,
        std::array<char, packed_attestation_hex_size + 1>& output) noexcept;

    [[nodiscard]] static bool compute_proof(
        const std::array<std::string_view, login_field_count>& fields,
        std::string_view machine_tag,
        std::string_view secret,
        std::array<char, attestation_proof_hex_size + 1>& output) noexcept;
};

} // namespace arcane::agent
