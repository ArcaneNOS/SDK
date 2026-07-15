#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace arcane::agent {

inline constexpr std::size_t maximum_login_packet_size = 4096;

struct rewritten_login_packet final {
    std::array<char, maximum_login_packet_size> bytes{};
    std::size_t size = 0;
};

class login_packet_rewriter final {
public:
    [[nodiscard]] static bool rewrite(
        std::string_view packet,
        std::string_view authorized_client_hash,
        rewritten_login_packet& output) noexcept;
};

} // namespace arcane::agent
