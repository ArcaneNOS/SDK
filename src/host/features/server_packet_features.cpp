#include "server_packet_features.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <string_view>

#include "packet_view.hpp"

namespace arcane::host {
namespace {

template <typename Integer>
[[nodiscard]] bool parse_integer(std::string_view text, Integer& output) noexcept {
    if (text.empty()) {
        return false;
    }
    Integer parsed{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
        return false;
    }
    output = parsed;
    return true;
}

[[nodiscard]] bool equals_ignore_case(std::string_view left, std::string_view right) noexcept {
    if (left.size() != right.size()) {
        return false;
    }
    for (std::size_t index = 0; index < left.size(); ++index) {
        const char a = left[index] >= 'A' && left[index] <= 'Z'
            ? static_cast<char>(left[index] - 'A' + 'a') : left[index];
        const char b = right[index] >= 'A' && right[index] <= 'Z'
            ? static_cast<char>(right[index] - 'A' + 'a') : right[index];
        if (a != b) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::int32_t default_reward_buff_card(community_reward_type type) noexcept {
    switch (type) {
        case community_reward_type::experience_boost: return 5023;
        case community_reward_type::double_drop_chance: return 5024;
        case community_reward_type::double_raid_box_chance: return 5025;
        default: return 0;
    }
}

[[nodiscard]] bool split_raid_row(
    std::string_view token,
    raid_box_drop_row& row) noexcept {
    std::array<std::string_view, 4> fields{};
    std::size_t count = 0;
    std::size_t cursor = 0;
    while (cursor <= token.size() && count < fields.size()) {
        const std::size_t dot = token.find('.', cursor);
        const std::size_t end = dot == std::string_view::npos ? token.size() : dot;
        fields[count++] = token.substr(cursor, end - cursor);
        if (dot == std::string_view::npos) {
            break;
        }
        cursor = dot + 1;
    }
    return count == fields.size() &&
        parse_integer(fields[0], row.item_vnum) &&
        parse_integer(fields[1], row.amount) &&
        parse_integer(fields[2], row.upgrade) &&
        parse_integer(fields[3], row.chance_basis_points);
}

template <typename Value, std::size_t Capacity, typename Predicate>
[[nodiscard]] bool bounded_toggle(
    std::array<Value, Capacity>& values,
    std::size_t& count,
    Value value,
    bool enabled,
    Predicate matches) noexcept {
    const auto begin = values.begin();
    const auto end = begin + count;
    const auto found = std::find_if(begin, end, matches);
    if (enabled) {
        if (found != end) {
            *found = value;
        } else if (count < values.size()) {
            values[count++] = value;
        } else {
            return false;
        }
        return true;
    }
    if (found != end) {
        std::move(found + 1, end, found);
        values[--count] = {};
        return true;
    }
    return false;
}

} // namespace

void server_packet_features::dispatch(std::string_view packet) noexcept {
    const packet_view view(packet);
    if (!view.valid()) {
        return;
    }
    const std::string_view header = view.header();
    if (header == "cqst") dispatch_community_quests(packet);
    else if (header == "arc_tmr") dispatch_status_timers(packet);
    else if (header == "arc_spset") dispatch_specialist_build_sets(packet);
    else if (header == "gest" || header == "geres" || header == "gefin") dispatch_gold_eater(packet);
    else if (header == "ark_boss" || header == "mapout") {
        dispatch_map_boss(packet);
        if (header == "mapout") {
            clear_map_interaction_state(true);
        }
    }
    else if (header == "rbxdrop") dispatch_raid_box_drop(packet);
    else if (header == "ftpt") dispatch_ftpt(packet);
    else if (header == "arc_tblk") dispatch_target_block(packet);
    else if (header == "arc_gtalk") dispatch_guard_talk(packet);
    else if (header == "ark_ico") dispatch_rank_icon(packet);
    else if (header == "bpo" || header == "bpm" || header == "bpm2" ||
             header == "bpp" || header == "bpt") dispatch_battle_pass(packet);
    else if (header == "rdlst" || header == "rdlsthd" || header == "rdlstf" ||
             header == "rdlstfhd" || header == "rdlstsky" || header == "rdlstv" ||
             header == "rdlstskyv" || header == "rl") dispatch_raid_list(packet);
    else if (header == "c_map") clear_map_interaction_state(false);
    else if (header == "mapclear") clear_map_interaction_state(true);

    if (header == "NsTeST" || header == "at" || header == "c_map") {
        if (connection_.phase != connection_phase::world) {
            connection_.phase = connection_phase::world;
            ++connection_.revision;
        }
    } else if (header == "failc") {
        if (connection_.phase != connection_phase::disconnected) {
            connection_.phase = connection_phase::disconnected;
            ++connection_.revision;
        }
    }
}

void server_packet_features::dispatch_sent(std::string_view packet) noexcept {
    const packet_view view(packet);
    if (!view.valid()) {
        return;
    }
    if (view.header() == "NoS0577" && connection_.phase != connection_phase::authenticating) {
        connection_.phase = connection_phase::authenticating;
        ++connection_.revision;
    }
}

void server_packet_features::dispatch_community_quests(std::string_view packet) noexcept {
    const packet_view view(packet);
    std::int32_t remaining = 0;
    std::size_t row_count = 0;
    if (view.size() < 3 || !view.integer(1, remaining) || !view.integer(2, row_count) ||
        row_count > community_quest_state::maximum_rows) {
        return;
    }
    if (row_count == 0) {
        community_quests_.remaining_minutes = remaining;
        community_quests_.row_count = 0;
        ++community_quests_.revision;
        return;
    }

    const std::size_t available = view.size() - 3;
    std::size_t row_width = 8;
    for (const std::size_t candidate : {12U, 11U, 10U, 9U}) {
        if (available >= row_count * candidate) {
            row_width = candidate;
            break;
        }
    }
    if (available < row_count * row_width) {
        return;
    }

    community_quest_state next{};
    next.remaining_minutes = remaining;
    next.row_count = row_count;
    next.revision = community_quests_.revision + 1;
    for (std::size_t row_index = 0; row_index < row_count; ++row_index) {
        const std::size_t base = 3 + row_index * row_width;
        std::array<std::int32_t, 12> values{};
        for (std::size_t column = 0; column < row_width; ++column) {
            if (!view.integer(base + column, values[column])) {
                return;
            }
        }
        community_quest_row& row = next.rows[row_index];
        row.quest_type = static_cast<community_quest_type>(values[0]);
        row.current_value = values[1];
        row.target_value = values[2];
        row.completed = values[3] != 0;
        row.contributed_today = values[4] != 0;
        row.active_buff = values[5] != 0;
        row.reward_type = static_cast<community_reward_type>(values[6]);
        row.reward_value = values[7];
        row.reward_buff_card_id = default_reward_buff_card(row.reward_type);
        if (row_width == 9 || row_width >= 11) {
            row.reward_buff_card_id = values[8] >= 100
                ? values[8] : default_reward_buff_card(row.reward_type);
        }
        if (row_width >= 12) {
            row.personal_contribution_value = values[9];
            row.personal_required_contribution = values[10];
            row.personal_contribution_percent = values[11];
        } else {
            row.personal_contribution_percent = row.contributed_today ? 100 : 0;
        }
    }
    community_quests_ = next;
}

void server_packet_features::dispatch_status_timers(std::string_view packet) noexcept {
    const packet_view view(packet);
    if (view.size() < 11) {
        return;
    }
    status_timer_state next{};
    if (!view.integer(1, next.instant_combat_seconds) ||
        !view.integer(2, next.act4_angel_percent) ||
        !view.integer(3, next.act4_demon_percent) ||
        !next.act4_raid_element.assign(view.token(4)) ||
        !view.integer(5, next.act4_raid_seconds) ||
        !view.integer(6, next.zenas_pvp_state) ||
        !view.integer(7, next.zenas_pvp_seconds) ||
        !view.integer(8, next.erenia_pvp_state) ||
        !view.integer(9, next.erenia_pvp_seconds)) {
        return;
    }
    if (!view.integer(10, next.caligor_seconds)) {
        return;
    }
    // The server extended arc_tmr with three active-event countdowns. Keep
    // the original 10-field payload compatible while consuming the complete
    // current contract when those fields are present.
    if (view.size() >= 14 &&
        (!view.integer(11, next.amarok_seconds) ||
         !view.integer(12, next.asgobas_instant_combat_seconds) ||
         !view.integer(13, next.clol_seconds))) {
        return;
    }
    // Second extension: Fernon time-space (state/seconds/gauge percent) and the
    // Fernon access window (open flag + countdown to close or next opening).
    if (view.size() >= 19 &&
        (!view.integer(14, next.fernon_pvp_state) ||
         !view.integer(15, next.fernon_pvp_seconds) ||
         !view.integer(16, next.fernon_gauge_percent) ||
         !view.integer(17, next.fernon_window_open) ||
         !view.integer(18, next.fernon_window_seconds))) {
        return;
    }
    // Third extension: Pillar of Hope, the odd-hour counterpart to Instant Combat.
    if (view.size() >= 20 && !view.integer(19, next.pillar_of_hope_seconds)) {
        return;
    }
    next.received_at = std::chrono::steady_clock::now();
    next.revision = status_timers_.revision + 1;
    status_timers_ = next;
}

void server_packet_features::dispatch_specialist_build_sets(std::string_view packet) noexcept {
    const packet_view view(packet);
    std::uint32_t active = 0;
    if (view.size() < 2 || !view.integer(1, active)) {
        return;
    }
    specialist_build_set_state next{};
    next.active_set = active == 2 ? 2U : 1U;
    std::uint32_t value = 0;
    next.success = view.integer(2, value) && value != 0;
    next.second_unlocked = !view.integer(3, value) || value != 0;
    (void)view.integer(4, next.transport_id);
    next.revision = specialist_build_sets_.revision + 1;
    specialist_build_sets_ = next;
}

void server_packet_features::dispatch_gold_eater(std::string_view packet) noexcept {
    const packet_view view(packet);
    if (view.header() == "gest") {
        gold_eater_state next{};
        next.active = true;
        (void)view.integer(1, next.spin_cost);
        next.phase = gold_eater_phase::ready;
        next.revision = gold_eater_.revision + 1;
        gold_eater_ = next;
        return;
    }
    if (view.header() == "gefin") {
        if (gold_eater_.active) {
            gold_eater_.phase = gold_eater_phase::delivered;
            ++gold_eater_.revision;
        }
        return;
    }

    std::size_t selected = 0;
    std::size_t reward_count = 0;
    std::uint32_t spin_cost = 0;
    if (view.size() < 4 || !view.integer(1, selected) || !view.integer(2, spin_cost) ||
        !view.integer(3, reward_count) || reward_count > gold_eater_state::maximum_rewards ||
        view.size() < 4 + reward_count * 3) {
        return;
    }
    gold_eater_state next{};
    next.active = true;
    next.spin_cost = spin_cost;
    next.reward_count = reward_count;
    next.selected_index = selected;
    next.phase = gold_eater_phase::spinning;
    next.revision = gold_eater_.revision + 1;
    for (std::size_t index = 0; index < reward_count; ++index) {
        gold_eater_reward& reward = next.rewards[index];
        const std::size_t base = 4 + index * 3;
        if (!view.integer(base, reward.item_vnum) || !view.integer(base + 1, reward.amount) ||
            !view.integer(base + 2, reward.tier)) {
            return;
        }
        reward.selected = index == selected;
    }
    gold_eater_ = next;
}

void server_packet_features::dispatch_map_boss(std::string_view packet) noexcept {
    const packet_view view(packet);
    if (view.header() == "mapout" || view.size() < 2 ||
        equals_ignore_case(view.token(1), "hide") || equals_ignore_case(view.token(1), "clear")) {
        map_boss_.visible = false;
        map_boss_.message_template.clear();
        ++map_boss_.revision;
        return;
    }

    std::int32_t current = 0;
    std::int32_t target = 0;
    if (!view.integer(1, current) || !view.integer(2, target) || target <= 0) {
        return;
    }
    map_boss_state next{};
    next.visible = true;
    next.current = std::clamp(current, 0, target);
    next.target = target;
    if (view.size() > 3) {
        const std::size_t template_offset = static_cast<std::size_t>(
            view.token(3).data() - packet.data());
        if (!next.message_template.assign(packet.substr(template_offset))) {
            return;
        }
    } else if (!next.message_template.assign("Kill {current}/{target} mobs before next boss")) {
        return;
    }
    next.revision = map_boss_.revision + 1;
    map_boss_ = next;
}

void server_packet_features::dispatch_raid_box_drop(std::string_view packet) noexcept {
    const packet_view view(packet);
    raid_box_drop_state next{};
    std::size_t row_count = 0;
    if (view.size() < 5 || !view.integer(1, next.box_vnum) ||
        !view.integer(2, next.minimum_rolls) || !view.integer(3, next.maximum_rolls) ||
        !view.integer(4, row_count) || row_count > raid_box_drop_state::maximum_rows ||
        view.size() < 5 + row_count) {
        return;
    }
    next.available = true;
    next.row_count = row_count;
    next.revision = raid_box_drop_.revision + 1;
    for (std::size_t index = 0; index < row_count; ++index) {
        if (!split_raid_row(view.token(5 + index), next.rows[index])) {
            return;
        }
    }
    raid_box_drop_ = next;
}

void server_packet_features::dispatch_ftpt(std::string_view packet) noexcept {
    const packet_view view(packet);
    std::int32_t type = 0;
    std::int32_t current = 0;
    std::int32_t maximum = 100;
    if (view.size() < 3 || !view.integer(1, type) || type != 2 || !view.integer(2, current)) {
        return;
    }
    if (view.size() > 3 && !view.integer(3, maximum)) {
        return;
    }
    if (maximum <= 0) {
        return;
    }
    ftpt_.holy_style = true;
    ftpt_.maximum = maximum;
    ftpt_.current = std::clamp(current, 0, maximum);
    ++ftpt_.revision;
}

void server_packet_features::dispatch_target_block(std::string_view packet) noexcept {
    const packet_view view(packet);
    target_block value{};
    std::int32_t enabled = 0;
    if (view.size() < 4 || !view.integer(1, value.visual_type) ||
        !view.integer(2, value.entity_id) || !view.integer(3, enabled) ||
        value.visual_type <= 0 || value.entity_id <= 0) {
        return;
    }
    if (bounded_toggle(
        target_blocks_, target_block_count_, value, enabled != 0,
        [value](const target_block& entry) {
            return entry.visual_type == value.visual_type && entry.entity_id == value.entity_id;
        })) {
        ++target_block_revision_;
    }
}

void server_packet_features::dispatch_guard_talk(std::string_view packet) noexcept {
    const packet_view view(packet);
    std::int32_t entity_id = 0;
    std::int32_t enabled = 0;
    if (view.size() < 3 || !view.integer(1, entity_id) || !view.integer(2, enabled) || entity_id <= 0) {
        return;
    }
    if (bounded_toggle(
        talkable_guards_, talkable_guard_count_, entity_id, enabled != 0,
        [entity_id](std::int32_t entry) { return entry == entity_id; })) {
        ++talkable_guard_revision_;
    }
}

void server_packet_features::dispatch_rank_icon(std::string_view packet) noexcept {
    const packet_view view(packet);
    rank_icon value{};
    if (view.size() < 3 || !view.integer(1, value.character_id) ||
        !view.integer(2, value.image_id) || value.character_id <= 0) {
        return;
    }
    if (bounded_toggle(
        rank_icons_, rank_icon_count_, value, value.image_id != 0,
        [value](const rank_icon& entry) { return entry.character_id == value.character_id; })) {
        ++rank_icon_revision_;
    }
}

void server_packet_features::clear_world_state() noexcept {
    clear_map_interaction_state(true);
}

void server_packet_features::on_connection_closed() noexcept {
    const std::uint64_t connection_revision = connection_.revision + 1;
    community_quests_ = {};
    status_timers_ = {};
    specialist_build_sets_ = {};
    gold_eater_ = {};
    raid_box_drop_ = {};
    ftpt_ = {};
    battle_pass_ = {};
    raid_list_ = {};
    connection_ = {};
    connection_.phase = connection_phase::disconnected;
    connection_.revision = connection_revision;
    clear_world_state();
}

void server_packet_features::clear_map_interaction_state(bool clear_rank_icons) noexcept {
    if (target_block_count_ != 0) {
        ++target_block_revision_;
    }
    target_blocks_.fill({});
    target_block_count_ = 0;
    if (talkable_guard_count_ != 0) {
        ++talkable_guard_revision_;
    }
    talkable_guards_.fill(0);
    talkable_guard_count_ = 0;
    if (clear_rank_icons) {
        if (rank_icon_count_ != 0) {
            ++rank_icon_revision_;
        }
        rank_icons_.fill({});
        rank_icon_count_ = 0;
    }
    map_boss_.visible = false;
    map_boss_.message_template.clear();
    ++map_boss_.revision;
}

bool server_packet_features::target_blocked(
    std::int32_t visual_type,
    std::int32_t entity_id) const noexcept {
    return std::find_if(
        target_blocks_.begin(), target_blocks_.begin() + target_block_count_,
        [visual_type, entity_id](const target_block& entry) {
            return (entry.visual_type == visual_type && entry.entity_id == entity_id) ||
                entry.entity_id == entity_id;
        }) != target_blocks_.begin() + target_block_count_;
}

bool server_packet_features::guard_talkable(std::int32_t entity_id) const noexcept {
    return std::find(
        talkable_guards_.begin(), talkable_guards_.begin() + talkable_guard_count_, entity_id) !=
        talkable_guards_.begin() + talkable_guard_count_;
}

std::uint16_t server_packet_features::rank_icon_for(std::int32_t character_id) const noexcept {
    const auto end = rank_icons_.begin() + rank_icon_count_;
    const auto found = std::find_if(
        rank_icons_.begin(), end,
        [character_id](const rank_icon& entry) { return entry.character_id == character_id; });
    return found == end ? 0 : found->image_id;
}

} // namespace arcane::host
