#include "upgrade_packet_rewriter.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <cstring>

namespace arcane::agent {
namespace {

constexpr std::size_t maximum_tokens = 16U;
constexpr std::size_t booster_token_index = 7U;

struct token_span final {
    std::size_t begin = 0;
    std::size_t end = 0;
};

[[nodiscard]] bool separator(char value) noexcept {
    return value == ' ' || value == '\x0B';
}

[[nodiscard]] bool tokenize(
    std::string_view packet,
    std::array<token_span, maximum_tokens>& tokens,
    std::size_t& count) noexcept {
    count = 0;
    std::size_t cursor = 0;
    while (cursor < packet.size()) {
        while (cursor < packet.size() && separator(packet[cursor])) {
            ++cursor;
        }
        if (cursor == packet.size()) {
            break;
        }
        if (count == tokens.size()) {
            return false;
        }
        const std::size_t begin = cursor;
        while (cursor < packet.size() && !separator(packet[cursor])) {
            ++cursor;
        }
        tokens[count++] = {begin, cursor};
    }
    return true;
}

[[nodiscard]] std::string_view token(
    std::string_view packet,
    const token_span& span) noexcept {
    return packet.substr(span.begin, span.end - span.begin);
}

[[nodiscard]] bool supported_type(std::uint32_t value) noexcept {
    return value == 1U || value == 9U || value == 20U || value == 25U ||
        value == 26U || value == 43U;
}

[[nodiscard]] bool inspect(
    std::string_view packet,
    std::array<token_span, maximum_tokens>& tokens,
    std::size_t& count) noexcept {
    if (packet.empty() || packet.size() >= maximum_upgrade_packet_size ||
        !tokenize(packet, tokens, count) || count < 4U ||
        token(packet, tokens[0]) != "up_gr") {
        return false;
    }
    std::uint32_t type = 0;
    const std::string_view type_token = token(packet, tokens[1]);
    const auto parsed = std::from_chars(
        type_token.data(), type_token.data() + type_token.size(), type);
    return parsed.ec == std::errc{} && parsed.ptr == type_token.data() + type_token.size() &&
        supported_type(type);
}

[[nodiscard]] bool append(
    rewritten_upgrade_packet& output,
    char value) noexcept {
    if (output.size + 1U >= output.bytes.size()) {
        return false;
    }
    output.bytes[output.size++] = value;
    output.bytes[output.size] = '\0';
    return true;
}

} // namespace

bool upgrade_packet_rewriter::supported(std::string_view packet) noexcept {
    std::array<token_span, maximum_tokens> tokens{};
    std::size_t count = 0;
    return inspect(packet, tokens, count);
}

bool upgrade_packet_rewriter::rewrite(
    std::string_view packet,
    bool booster_enabled,
    rewritten_upgrade_packet& output) noexcept {
    output = {};
    std::array<token_span, maximum_tokens> tokens{};
    std::size_t count = 0;
    if (!inspect(packet, tokens, count)) {
        return false;
    }
    std::memcpy(output.bytes.data(), packet.data(), packet.size());
    output.size = packet.size();
    output.bytes[output.size] = '\0';
    if (count > booster_token_index) {
        const token_span& booster = tokens[booster_token_index];
        const char desired = booster_enabled ? '1' : '0';
        const std::size_t token_size = booster.end - booster.begin;
        if (token_size == 1U && output.bytes[booster.begin] == desired) {
            return true;
        }
        const std::size_t rewritten_size = output.size - token_size + 1U;
        if (rewritten_size >= output.bytes.size()) {
            output = {};
            return false;
        }
        std::memmove(
            output.bytes.data() + booster.begin + 1U,
            output.bytes.data() + booster.end,
            output.size - booster.end);
        output.bytes[booster.begin] = desired;
        output.size = rewritten_size;
        output.bytes[output.size] = '\0';
        output.changed = true;
        return true;
    }
    std::size_t suffix_begin = output.size;
    while (suffix_begin != 0U && separator(output.bytes[suffix_begin - 1U])) {
        --suffix_begin;
    }
    const std::string_view suffix = packet.substr(suffix_begin);
    output.size = suffix_begin;
    output.bytes[output.size] = '\0';
    while (count <= booster_token_index) {
        if (output.size == 0 || !separator(output.bytes[output.size - 1U])) {
            if (!append(output, ' ')) {
                output = {};
                return false;
            }
        }
        const char value = count == booster_token_index && booster_enabled ? '1' : '0';
        if (!append(output, value)) {
            output = {};
            return false;
        }
        ++count;
    }
    for (const char value : suffix) {
        if (!append(output, value)) {
            output = {};
            return false;
        }
    }
    output.changed = true;
    return true;
}

} // namespace arcane::agent
