#include "server_packet_features.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

#include "packet_view.hpp"

namespace arcane::host {
namespace {

constexpr std::size_t mission_width = 12;
constexpr std::size_t reward_width = 8;

[[nodiscard]] battle_pass_mission_state mission_state(
    std::int32_t raw,
    std::int32_t current,
    std::int32_t target) noexcept {
    if (raw == -999) return battle_pass_mission_state::locked;
    if (raw == -998) return battle_pass_mission_state::completed;
    if (raw == -997) return battle_pass_mission_state::expired;
    if (current < target && current == -1) return battle_pass_mission_state::unavailable;
    if (current < target) return battle_pass_mission_state::in_progress;
    return battle_pass_mission_state::completed;
}

[[nodiscard]] int hex_nibble(char value) noexcept {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    return -1;
}

[[nodiscard]] bool decode_parameter(
    std::string_view token,
    battle_pass_mission& mission) noexcept {
    std::int32_t numeric = 0;
    const auto result = std::from_chars(token.data(), token.data() + token.size(), numeric);
    if (result.ec == std::errc{} && result.ptr == token.data() + token.size()) {
        mission.parameter_value = numeric;
        mission.parameter_is_text = false;
        return true;
    }

    constexpr std::string_view prefix = "txt_";
    if (token.starts_with(prefix)) {
        token.remove_prefix(prefix.size());
    }
    std::array<char, 96> decoded{};
    std::size_t source = 0;
    std::size_t target = 0;
    while (source < token.size() && target + 1 < decoded.size()) {
        if (token[source] == '%' && source + 2 < token.size()) {
            const int high = hex_nibble(token[source + 1]);
            const int low = hex_nibble(token[source + 2]);
            if (high >= 0 && low >= 0) {
                decoded[target++] = static_cast<char>((high << 4) | low);
                source += 3;
                continue;
            }
        }
        decoded[target++] = token[source++];
    }
    if (source != token.size()) {
        return false;
    }
    mission.parameter_is_text = true;
    return mission.parameter_text.assign({decoded.data(), target});
}

[[nodiscard]] bool decode_mission(
    const packet_view& view,
    std::size_t base,
    battle_pass_mission& mission) noexcept {
    if (!view.integer(base, mission.select_id) ||
        !view.integer(base + 1, mission.mission_type) ||
        !view.integer(base + 2, mission.mission_group) ||
        !view.integer(base + 3, mission.current) ||
        !view.integer(base + 4, mission.target) ||
        !decode_parameter(view.token(base + 5), mission) ||
        !view.integer(base + 6, mission.auxiliary_icon) ||
        !view.integer(base + 7, mission.raw_status) ||
        !view.integer(base + 8, mission.auxiliary_variant)) {
        return false;
    }
    mission.state = mission_state(mission.raw_status, mission.current, mission.target);
    return true;
}

[[nodiscard]] bool absolute_i16(std::int16_t value, std::uint16_t& output) noexcept {
    const std::int32_t wide = value;
    if (wide == std::numeric_limits<std::int16_t>::min()) {
        return false;
    }
    output = static_cast<std::uint16_t>(wide < 0 ? -wide : wide);
    return true;
}

} // namespace

void server_packet_features::dispatch_battle_pass(std::string_view packet) noexcept {
    const packet_view view(packet);
    if (!view.valid()) {
        return;
    }
    battle_pass_state next = battle_pass_;

    if (view.header() == "bpo") {
        std::int16_t control = 0;
        if (view.size() < 2 || !view.integer(1, control)) return;
        if (control == -2) {
            next.auxiliary_mode = 0;
            next.auxiliary_values.fill(0);
            next.auxiliary_count = 0;
        } else if (control == -3 || control == -4) {
            next.auxiliary_mode = control == -3 ? 1 : 2;
        } else {
            const std::size_t count = view.size() - 1;
            if (count > next.auxiliary_values.size()) return;
            std::array<std::int16_t, battle_pass_state::maximum_auxiliary_values> values{};
            for (std::size_t index = 0; index < count; ++index) {
                if (!view.integer(index + 1, values[index])) return;
            }
            next.auxiliary_values = values;
            next.auxiliary_count = count;
        }
    } else if (view.header() == "bpm") {
        std::size_t count = 0;
        std::int32_t enabled = 0;
        if (view.size() < 6 || !view.integer(1, count) ||
            count > next.missions.size() || view.size() < 6 + count * mission_width ||
            !view.integer(2, enabled) || !view.integer(3, next.bar_maximum)) return;
        std::array<battle_pass_mission, battle_pass_state::maximum_missions> missions{};
        for (std::size_t index = 0; index < count; ++index) {
            if (!decode_mission(view, 6 + index * mission_width, missions[index])) return;
        }
        next.panel_enabled = enabled != 0;
        next.missions = missions;
        next.mission_count = count;
    } else if (view.header() == "bpm2") {
        const std::size_t count = (view.size() - 1) / mission_width;
        if (next.mission_count + count > next.missions.size()) return;
        for (std::size_t index = 0; index < count; ++index) {
            if (!decode_mission(
                    view,
                    1 + index * mission_width,
                    next.missions[next.mission_count + index])) return;
        }
        next.mission_count += count;
    } else if (view.header() == "bpp") {
        std::int32_t count_or_sentinel = 0;
        std::int32_t premium = 0;
        if (view.size() < 4 || !view.integer(1, count_or_sentinel) ||
            !view.integer(2, next.points) || !view.integer(3, premium)) return;
        next.premium_track = premium != 0;
        if (count_or_sentinel != 999) {
            if (count_or_sentinel < 0 ||
                static_cast<std::size_t>(count_or_sentinel) > next.rewards.size()) return;
            const std::size_t count = static_cast<std::size_t>(count_or_sentinel);
            if (view.size() < 4 + count * reward_width) return;
            std::array<battle_pass_reward, battle_pass_state::maximum_rewards> rewards{};
            for (std::size_t index = 0; index < count; ++index) {
                const std::size_t base = 4 + index * reward_width;
                std::int16_t free_item = 0;
                std::int16_t premium_item = 0;
                if (!view.integer(base, rewards[index].page) ||
                    !view.integer(base + 1, free_item) ||
                    !view.integer(base + 2, rewards[index].free_item_count) ||
                    !view.integer(base + 3, premium_item) ||
                    !view.integer(base + 4, rewards[index].premium_item_count) ||
                    !view.integer(base + 5, rewards[index].free_state) ||
                    !view.integer(base + 6, rewards[index].premium_state) ||
                    !view.integer(base + 7, rewards[index].row_style) ||
                    !absolute_i16(free_item, rewards[index].free_item_vnum) ||
                    !absolute_i16(premium_item, rewards[index].premium_item_vnum)) return;
            }
            next.rewards = rewards;
            next.reward_count = count;
        }
    } else if (view.header() == "bpt") {
        if (view.size() < 2 || !view.integer(1, next.header_minutes)) return;
        const std::size_t count = std::min(next.mission_count, view.size() - 2);
        for (std::size_t index = 0; index < count; ++index) {
            if (!view.integer(index + 2, next.missions[index].raw_status)) return;
            battle_pass_mission& mission = next.missions[index];
            mission.state = mission_state(mission.raw_status, mission.current, mission.target);
        }
    } else {
        return;
    }

    next.revision = battle_pass_.revision + 1;
    battle_pass_ = next;
}

} // namespace arcane::host
