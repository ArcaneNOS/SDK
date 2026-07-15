#include "login_packet_rewriter.hpp"

#include "login_attestation.hpp"

#include <algorithm>
#include <array>

namespace arcane::agent {
namespace {

struct token_span final {
    std::size_t begin = 0;
    std::size_t end = 0;
};

constexpr std::size_t maximum_token_count = 9;

[[nodiscard]] constexpr bool is_separator(char value) noexcept {
    return value == ' ' || value == '\v' || value == '\t' || value == '\r' || value == '\n';
}

[[nodiscard]] constexpr bool is_hex(char value) noexcept {
    return (value >= '0' && value <= '9') ||
        (value >= 'a' && value <= 'f') ||
        (value >= 'A' && value <= 'F');
}

[[nodiscard]] bool tokenize(
    std::string_view packet,
    std::array<token_span, maximum_token_count>& tokens,
    std::size_t& token_count) noexcept {
    token_count = 0;
    std::size_t cursor = 0;
    while (cursor < packet.size()) {
        while (cursor < packet.size() && is_separator(packet[cursor])) {
            ++cursor;
        }
        if (cursor == packet.size()) {
            break;
        }
        if (token_count == tokens.size()) {
            return false;
        }

        const std::size_t begin = cursor;
        while (cursor < packet.size() && !is_separator(packet[cursor])) {
            ++cursor;
        }
        tokens[token_count++] = token_span{begin, cursor};
    }
    return token_count == 8 || token_count == 9;
}

[[nodiscard]] std::string_view token(
    std::string_view packet,
    const token_span& span) noexcept {
    return packet.substr(span.begin, span.end - span.begin);
}

[[nodiscard]] bool append(
    rewritten_login_packet& output,
    std::string_view value) noexcept {
    if (value.size() > output.bytes.size() - output.size - 1) {
        return false;
    }
    std::copy(value.begin(), value.end(), output.bytes.begin() + output.size);
    output.size += value.size();
    output.bytes[output.size] = '\0';
    return true;
}

} // namespace

bool login_packet_rewriter::rewrite(
    std::string_view packet,
    std::string_view authorized_client_hash,
    rewritten_login_packet& output) noexcept {
    output = {};
    if (packet.empty() || packet.size() >= maximum_login_packet_size ||
        authorized_client_hash.size() != 64 ||
        !std::all_of(authorized_client_hash.begin(), authorized_client_hash.end(), is_hex)) {
        return false;
    }

    std::array<token_span, maximum_token_count> tokens{};
    std::size_t token_count = 0;
    if (!tokenize(packet, tokens, token_count) || token(packet, tokens[0]) != "NoS0577") {
        return false;
    }

    std::array<char, 64> normalized_hash{};
    std::transform(
        authorized_client_hash.begin(),
        authorized_client_hash.end(),
        normalized_hash.begin(),
        [](char value) noexcept {
            return value >= 'A' && value <= 'F'
                ? static_cast<char>(value - 'A' + 'a')
                : value;
        });

    std::array<std::string_view, login_field_count> fields{};
    for (std::size_t index = 0; index < fields.size(); ++index) {
        fields[index] = index == 7
            ? std::string_view(normalized_hash.data(), normalized_hash.size())
            : token(packet, tokens[index]);
    }

    std::array<char, packed_attestation_hex_size + 1> attestation{};
    if (!login_attestation::create_packed(fields, attestation)) {
        return false;
    }

    for (std::size_t index = 0; index < fields.size(); ++index) {
        if (index != 0 && !append(output, " ")) {
            return false;
        }
        if (!append(output, fields[index])) {
            return false;
        }
    }
    return append(output, " ") && append(
        output,
        std::string_view(attestation.data(), packed_attestation_hex_size));
}

} // namespace arcane::agent
