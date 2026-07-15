#include "login_packet_rewriter.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

namespace arcane::agent {
namespace {

struct token_span final {
    std::size_t begin = 0;
    std::size_t end = 0;
};

constexpr std::size_t maximum_token_count = 9;
constexpr std::size_t maximum_jwt_size = 2048;
constexpr std::size_t maximum_jwt_payload_size = 1536;
constexpr std::string_view nonce_claim = "\"nos0577_nonce\"";

[[nodiscard]] constexpr bool is_separator(char value) noexcept {
    return value == ' ' || value == '\v' || value == '\t' || value == '\r' || value == '\n';
}

[[nodiscard]] constexpr bool is_hex(char value) noexcept {
    return (value >= '0' && value <= '9') ||
        (value >= 'a' && value <= 'f') ||
        (value >= 'A' && value <= 'F');
}

[[nodiscard]] constexpr int hex_value(char value) noexcept {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    return -1;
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

[[nodiscard]] bool decode_hex(
    std::string_view input,
    std::array<char, maximum_jwt_size>& output,
    std::size_t& output_size) noexcept {
    output_size = 0;
    if (input.empty() || (input.size() % 2) != 0 || input.size() / 2 >= output.size()) {
        return false;
    }
    for (std::size_t index = 0; index < input.size(); index += 2) {
        const int high = hex_value(input[index]);
        const int low = hex_value(input[index + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        output[output_size++] = static_cast<char>((high << 4) | low);
    }
    output[output_size] = '\0';
    return true;
}

[[nodiscard]] constexpr int base64url_value(char value) noexcept {
    if (value >= 'A' && value <= 'Z') return value - 'A';
    if (value >= 'a' && value <= 'z') return value - 'a' + 26;
    if (value >= '0' && value <= '9') return value - '0' + 52;
    if (value == '-') return 62;
    if (value == '_') return 63;
    return -1;
}

[[nodiscard]] bool decode_base64url(
    std::string_view input,
    std::array<char, maximum_jwt_payload_size>& output,
    std::size_t& output_size) noexcept {
    output_size = 0;
    if (input.empty()) {
        return false;
    }

    std::uint32_t accumulator = 0;
    unsigned bit_count = 0;
    bool padding_started = false;
    std::size_t padding_count = 0;
    for (char value : input) {
        if (value == '=') {
            padding_started = true;
            if (++padding_count > 2) {
                return false;
            }
            continue;
        }
        if (padding_started) {
            return false;
        }

        const int decoded = base64url_value(value);
        if (decoded < 0) {
            return false;
        }
        accumulator = (accumulator << 6U) | static_cast<std::uint32_t>(decoded);
        bit_count += 6;
        if (bit_count >= 8) {
            bit_count -= 8;
            if (output_size + 1 >= output.size()) {
                return false;
            }
            output[output_size++] = static_cast<char>((accumulator >> bit_count) & 0xFFU);
            if (bit_count == 0) {
                accumulator = 0;
            } else {
                accumulator &= (1U << bit_count) - 1U;
            }
        }
    }

    if (bit_count == 6 || (bit_count != 0 && accumulator != 0)) {
        return false;
    }
    output[output_size] = '\0';
    return true;
}

[[nodiscard]] bool extract_nonce(
    std::string_view json,
    std::string_view& nonce) noexcept {
    std::size_t search_from = 0;
    while (search_from < json.size()) {
        const std::size_t key = json.find(nonce_claim, search_from);
        if (key == std::string_view::npos) {
            return false;
        }

        std::size_t previous = key;
        while (previous > 0 && (json[previous - 1] == ' ' || json[previous - 1] == '\t' ||
                                json[previous - 1] == '\r' || json[previous - 1] == '\n')) {
            --previous;
        }
        if (previous != 0 && json[previous - 1] != '{' && json[previous - 1] != ',') {
            search_from = key + nonce_claim.size();
            continue;
        }

        std::size_t cursor = key + nonce_claim.size();
        while (cursor < json.size() && (json[cursor] == ' ' || json[cursor] == '\t' ||
                                        json[cursor] == '\r' || json[cursor] == '\n')) {
            ++cursor;
        }
        if (cursor == json.size() || json[cursor++] != ':') {
            return false;
        }
        while (cursor < json.size() && (json[cursor] == ' ' || json[cursor] == '\t' ||
                                        json[cursor] == '\r' || json[cursor] == '\n')) {
            ++cursor;
        }
        if (cursor == json.size() || json[cursor++] != '"') {
            return false;
        }

        const std::size_t begin = cursor;
        while (cursor < json.size() && json[cursor] != '"') {
            if (json[cursor] == '\\' || static_cast<unsigned char>(json[cursor]) < 0x20U) {
                return false;
            }
            ++cursor;
        }
        if (cursor == json.size()) {
            return false;
        }

        nonce = json.substr(begin, cursor - begin);
        return nonce.size() >= 32 && nonce.size() <= 128 &&
            std::all_of(nonce.begin(), nonce.end(), is_hex);
    }
    return false;
}

[[nodiscard]] bool nonce_from_hex_jwt(
    std::string_view encoded_token,
    std::string_view& nonce,
    std::array<char, maximum_jwt_size>& jwt,
    std::array<char, maximum_jwt_payload_size>& payload) noexcept {
    std::size_t jwt_size = 0;
    if (!decode_hex(encoded_token, jwt, jwt_size)) {
        return false;
    }
    const std::string_view jwt_view(jwt.data(), jwt_size);
    const std::size_t first_dot = jwt_view.find('.');
    if (first_dot == std::string_view::npos) {
        return false;
    }
    const std::size_t second_dot = jwt_view.find('.', first_dot + 1);
    if (second_dot == std::string_view::npos || second_dot == first_dot + 1 ||
        jwt_view.find('.', second_dot + 1) != std::string_view::npos) {
        return false;
    }

    std::size_t payload_size = 0;
    if (!decode_base64url(
            jwt_view.substr(first_dot + 1, second_dot - first_dot - 1), payload, payload_size)) {
        return false;
    }
    return extract_nonce(std::string_view(payload.data(), payload_size), nonce);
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

[[nodiscard]] bool append_lower_hex(
    rewritten_login_packet& output,
    std::string_view value) noexcept {
    if (value.size() > output.bytes.size() - output.size - 1) {
        return false;
    }
    for (char character : value) {
        output.bytes[output.size++] = character >= 'A' && character <= 'F'
            ? static_cast<char>(character - 'A' + 'a')
            : character;
    }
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

    std::array<char, maximum_jwt_size> jwt{};
    std::array<char, maximum_jwt_payload_size> payload{};
    std::string_view signed_nonce;
    if (!nonce_from_hex_jwt(token(packet, tokens[1]), signed_nonce, jwt, payload)) {
        return false;
    }

    for (std::size_t index = 0; index < 8; ++index) {
        if (index != 0 && !append(output, " ")) {
            return false;
        }
        const std::string_view value = index == 4 ? signed_nonce : token(packet, tokens[index]);
        const bool appended = index == 7
            ? append_lower_hex(output, authorized_client_hash)
            : append(output, value);
        if (!appended) {
            return false;
        }
    }

    std::fill(jwt.begin(), jwt.end(), '\0');
    std::fill(payload.begin(), payload.end(), '\0');
    return true;
}

} // namespace arcane::agent
