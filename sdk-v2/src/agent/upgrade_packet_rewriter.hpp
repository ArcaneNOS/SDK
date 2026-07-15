#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace arcane::agent {

inline constexpr std::size_t maximum_upgrade_packet_size = 4096U;

struct rewritten_upgrade_packet final {
    std::array<char, maximum_upgrade_packet_size> bytes{};
    std::size_t size = 0;
    bool changed = false;
};

class upgrade_packet_rewriter final {
public:
    [[nodiscard]] static bool supported(std::string_view packet) noexcept;
    [[nodiscard]] static bool rewrite(
        std::string_view packet,
        bool booster_enabled,
        rewritten_upgrade_packet& output) noexcept;
};

} // namespace arcane::agent
