#include <algorithm>
#include <array>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include "login_attestation.hpp"
#include "login_packet_rewriter.hpp"

namespace {

bool expect(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
    }
    return condition;
}

std::vector<std::string_view> tokens(std::string_view packet) {
    std::vector<std::string_view> output;
    std::size_t cursor = 0;
    while (cursor < packet.size()) {
        while (cursor < packet.size() &&
               (packet[cursor] == ' ' || packet[cursor] == '\v')) {
            ++cursor;
        }
        const std::size_t begin = cursor;
        while (cursor < packet.size() && packet[cursor] != ' ' && packet[cursor] != '\v') {
            ++cursor;
        }
        if (begin != cursor) {
            output.push_back(packet.substr(begin, cursor - begin));
        }
    }
    return output;
}

} // namespace

int main() {
    constexpr std::string_view hash =
        "19ba79fb2eca94a58ce4535211ccbcad6b7334df1c2d094360b6b54cc49f4f23";
    constexpr std::string_view auth = "61757468";

    arcane::agent::rewritten_login_packet rewritten{};
    const std::string v1_packet =
        "NoS0577 " + std::string(auth) + " launcher_EN installation nonce-1 1.2.3.4 2 old-hash "
        "0123456789abcdef0123456789abcdef";
    bool success = arcane::agent::login_packet_rewriter::rewrite(v1_packet, hash, rewritten);
    std::string_view rewritten_view(rewritten.bytes.data(), rewritten.size);
    std::vector<std::string_view> rewritten_tokens = tokens(rewritten_view);
    if (!expect(success, "legacy packet should rewrite") ||
        !expect(rewritten_tokens.size() == 9, "rewrite must emit the Delphi nine-token contract") ||
        !expect(rewritten_tokens[7] == hash, "rewrite must replace the client hash") ||
        !expect(rewritten_tokens[8].size() == arcane::agent::packed_attestation_hex_size,
                "rewrite must emit machine tag plus proof") ||
        !expect(std::all_of(rewritten_tokens[8].begin(), rewritten_tokens[8].end(), [](char value) {
                    return (value >= '0' && value <= '9') || (value >= 'a' && value <= 'f');
                }),
                "packed attestation must be lowercase hexadecimal")) {
        return 1;
    }
    std::array<std::string_view, arcane::agent::login_field_count> emitted_fields{};
    std::copy_n(rewritten_tokens.begin(), emitted_fields.size(), emitted_fields.begin());
    const std::string emitted_machine_tag(
        rewritten_tokens[8].substr(0, arcane::agent::machine_tag_hex_size));
    const std::string emitted_proof(
        rewritten_tokens[8].substr(
            arcane::agent::machine_tag_hex_size,
            arcane::agent::attestation_proof_hex_size));
    std::array<char, arcane::agent::attestation_proof_hex_size + 1> expected_emitted_proof{};
    if (!expect(arcane::agent::login_attestation::compute_proof(
                    emitted_fields,
                    emitted_machine_tag,
                    "arcane-nos0577-attestation-dev-secret-rotate-me",
                    expected_emitted_proof),
                "emitted proof should be independently reproducible") ||
        !expect(emitted_proof == std::string_view(
                    expected_emitted_proof.data(), arcane::agent::attestation_proof_hex_size),
                "emitted packet must validate with the LoginServer default secret")) {
        return 1;
    }

    const std::string v2_packet =
        "NoS0577 " + std::string(auth) + " launcher_EN installation nonce-1 1.2.3.4 2 anything";
    success = arcane::agent::login_packet_rewriter::rewrite(v2_packet, hash, rewritten);
    const std::vector<std::string_view> eight_token_rewrite =
        tokens(std::string_view(rewritten.bytes.data(), rewritten.size));
    if (!expect(success, "eight-token packet should rewrite") ||
        !expect(eight_token_rewrite.size() == 9,
                "eight-token game packet should receive the legacy attestation")) {
        return 1;
    }

    const std::string invalid =
        "NoS0577 auth launcher_EN installation nonce-1 1.2.3.4 2";
    if (!expect(!arcane::agent::login_packet_rewriter::rewrite(invalid, hash, rewritten),
                "packet without a client-hash field must fail open")) {
        return 1;
    }

    const std::array<std::string_view, arcane::agent::login_field_count> fields{
        "NoS0577", "61757468", "EU", "install-1", "nonce-1", "1.2.3.4", "0",
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
    };
    std::array<char, arcane::agent::attestation_proof_hex_size + 1> proof{};
    if (!expect(arcane::agent::login_attestation::compute_proof(
                    fields,
                    "0011223344556677",
                    "arcane-nos0577-attestation-dev-secret-rotate-me",
                    proof),
                "server-format HMAC should compute") ||
        !expect(std::string_view(proof.data(), arcane::agent::attestation_proof_hex_size) ==
                    "118592bdf40876d8",
                "HMAC must match the old Rust SDK and LoginServer vector")) {
        return 1;
    }
    return 0;
}
