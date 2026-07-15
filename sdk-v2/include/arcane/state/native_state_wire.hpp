#pragma once

#include <array>
#include <cstdint>
#include <type_traits>

namespace arcane::state::wire {

inline constexpr std::uint32_t map_has_fog = 1U << 0U;
inline constexpr std::uint32_t map_has_object = 1U << 1U;
inline constexpr std::uint32_t connection_has_channel = 1U << 0U;
inline constexpr std::uint32_t player_has_character = 1U << 0U;

struct map_color_sample final {
    std::uint32_t flags = 0;
    std::uint32_t fog_rgb = 0; // 0x00RRGGBB
    std::array<float, 2> fog_intensity{};
    std::array<float, 3> object_rgb{};
    std::array<float, 3> object_rgb_delta{};
};

struct connection_channel_sample final {
    std::uint32_t flags = 0;
    std::uint16_t server = 0;
    std::uint16_t channel = 0;
};

struct player_character_sample final {
    std::uint32_t flags = 0;
    std::int32_t character_id = 0;
};

static_assert(std::is_trivially_copyable_v<map_color_sample>);
static_assert(std::is_trivially_copyable_v<connection_channel_sample>);
static_assert(std::is_trivially_copyable_v<player_character_sample>);
static_assert(sizeof(map_color_sample) == 40);
static_assert(sizeof(connection_channel_sample) == 8);
static_assert(sizeof(player_character_sample) == 8);

} // namespace arcane::state::wire
