#include <iostream>
#include <string>
#include <string_view>

#include "login_packet_rewriter.hpp"

namespace {

std::string base64url(std::string_view input) {
    constexpr std::string_view alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string output;
    std::uint32_t accumulator = 0;
    unsigned bit_count = 0;
    for (const unsigned char value : input) {
        accumulator = (accumulator << 8U) | value;
        bit_count += 8;
        while (bit_count >= 6) {
            bit_count -= 6;
            output.push_back(alphabet[(accumulator >> bit_count) & 0x3FU]);
        }
    }
    if (bit_count != 0) {
        output.push_back(alphabet[(accumulator << (6U - bit_count)) & 0x3FU]);
    }
    return output;
}

std::string hex(std::string_view input) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string output;
    output.reserve(input.size() * 2);
    for (const unsigned char value : input) {
        output.push_back(digits[value >> 4U]);
        output.push_back(digits[value & 0x0FU]);
    }
    return output;
}

bool expect(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
    }
    return condition;
}

} // namespace

int main() {
    constexpr std::string_view nonce = "11223344556677889900aabbccddeeff";
    constexpr std::string_view hash =
        "19ba79fb2eca94a58ce4535211ccbcad6b7334df1c2d094360b6b54cc49f4f23";
    const std::string payload =
        "{\"account_id\":\"7\",\"nos0577_nonce\":\"" + std::string(nonce) +
        "\",\"hwid\":\"0011223344556677\"}";
    const std::string jwt = base64url("{\"alg\":\"HS256\"}") + "." + base64url(payload) + ".signature";
    const std::string auth = hex(jwt);

    arcane::agent::rewritten_login_packet rewritten{};
    const std::string v1_packet =
        "NoS0577 " + auth + " launcher_EN installation old-nonce 1.2.3.4 2 old-hash "
        "0123456789abcdef0123456789abcdef";
    bool success = arcane::agent::login_packet_rewriter::rewrite(v1_packet, hash, rewritten);
    const std::string expected =
        "NoS0577 " + auth + " launcher_EN installation " + std::string(nonce) +
        " 1.2.3.4 2 " + std::string(hash);
    if (!expect(success, "legacy packet should rewrite") ||
        !expect(std::string_view(rewritten.bytes.data(), rewritten.size) == expected,
                "rewrite must bind JWT nonce, replace hash, and remove V1 proof")) {
        return 1;
    }

    const std::string v2_packet =
        "NoS0577 " + auth + " launcher_EN installation anything 1.2.3.4 2 anything";
    success = arcane::agent::login_packet_rewriter::rewrite(v2_packet, hash, rewritten);
    if (!expect(success, "eight-token packet should rewrite") ||
        !expect(std::string_view(rewritten.bytes.data(), rewritten.size) == expected,
                "V2 rewrite should be canonical")) {
        return 1;
    }

    const std::string invalid =
        "NoS0577 not-hex launcher_EN installation anything 1.2.3.4 2 anything";
    if (!expect(!arcane::agent::login_packet_rewriter::rewrite(invalid, hash, rewritten),
                "invalid JWT must fail open without a replacement")) {
        return 1;
    }
    return 0;
}
