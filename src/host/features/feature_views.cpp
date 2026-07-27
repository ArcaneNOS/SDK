#include "feature_views.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>

#include <arcane/contracts/battle_pass_contract.hpp>
#include <arcane/ui/tnt_widgets.hpp>

#include "battle_pass_catalog.hpp"

namespace arcane::host {
namespace {

constexpr std::uint32_t action_select_specialist_set_1 = 0x0101;
constexpr std::uint32_t action_select_specialist_set_2 = 0x0102;
constexpr std::uint32_t action_gold_eater_spin = 0x0201;
constexpr std::uint32_t action_gold_eater_close = 0x0202;
constexpr std::uint32_t gold_reel_metadata_magic = 0x47000000U;
constexpr std::uint32_t gold_reward_label_magic = 0x48000000U;
constexpr std::uint32_t action_toggle_community_quests = 0xC001;
constexpr std::uint32_t action_toggle_status_timers = 0xC002;
constexpr std::uint32_t action_community_task_tab = 0xC011;
constexpr std::uint32_t action_community_progress_tab = 0xC012;
constexpr std::uint32_t action_community_first_row = 0xC021;
constexpr std::uint8_t community_task_group = 1;
constexpr std::uint8_t community_progress_group = 2;
constexpr std::uint8_t community_detail_group_base = 0x11;
constexpr std::uint32_t hud_icon_sheet = 0x5F000108U;
constexpr std::array<ui::sprite_rect, 3> community_icon_states{{
    {400, 454, 30, 30},
    {430, 454, 30, 30},
    {460, 454, 30, 30},
}};
constexpr std::array<ui::sprite_rect, 3> timer_icon_states{{
    {0, 0, 30, 30},
    {30, 0, 30, 30},
    {60, 0, 30, 30},
}};
constexpr ui::label_style text_white{0xFFFFFFFFU, 1, 4, 3};
constexpr ui::label_style text_warm{0xFFE5D7B7U, 1, 4, 3};
constexpr ui::label_style text_muted{0xFFA8A79CU, 1, 4, 3};
constexpr ui::label_style text_accent{0xFFFFD46AU, 1, 4, 3};
constexpr ui::label_style text_progress{0xFF84A2FFU, 1, 4, 3};
constexpr ui::label_style text_countdown{0xFFF4EBD2U, 2, 4, 3};

[[nodiscard]] std::string quest_title(community_quest_type type) {
    switch (type) {
        case community_quest_type::kill_monsters: return "Defeat monsters";
        case community_quest_type::complete_quests: return "Complete quests";
        case community_quest_type::complete_raids: return "Complete raids";
        default: return "Community objective";
    }
}

[[nodiscard]] std::string integer_pair(std::int32_t current, std::int32_t target) {
    return std::to_string(current) + "/" + std::to_string(target);
}

[[nodiscard]] std::string grouped_integer(std::uint32_t value) {
    const std::string digits = std::to_string(value);
    std::string grouped;
    grouped.reserve(digits.size() + digits.size() / 3U);
    for (std::size_t index = 0; index < digits.size(); ++index) {
        if (index != 0 && (digits.size() - index) % 3U == 0) {
            grouped.push_back(' ');
        }
        grouped.push_back(digits[index]);
    }
    return grouped;
}

[[nodiscard]] std::uint32_t gold_reel_metadata(
    const gold_eater_state& state) noexcept {
    return gold_reel_metadata_magic |
        (static_cast<std::uint32_t>(state.phase) << 16U) |
        (static_cast<std::uint32_t>(state.selected_index & 0xFFU) << 8U) |
        static_cast<std::uint32_t>(state.reward_count & 0xFFU);
}

[[nodiscard]] std::string minute_duration(std::int32_t total_minutes) {
    total_minutes = std::max(total_minutes, 0);
    const std::int32_t days = total_minutes / (24 * 60);
    const std::int32_t hours = (total_minutes / 60) % 24;
    const std::int32_t minutes = total_minutes % 60;
    if (days != 0) {
        return std::to_string(days) + "d " + std::to_string(hours) + "h " +
            std::to_string(minutes) + "m";
    }
    if (hours != 0) {
        return std::to_string(hours) + "h " + std::to_string(minutes) + "m";
    }
    return std::to_string(minutes) + "m";
}

void mark_subtree_group(ui::tree& tree, ui::widget_id root, std::uint8_t group) {
    for (ui::component& component : tree.components()) {
        ui::widget_id cursor = component.id;
        while (cursor.slot != 0) {
            if (cursor == root) {
                component.visibility_group = group;
                break;
            }
            const ui::component* parent = tree.find(cursor);
            cursor = parent == nullptr ? ui::widget_id{} : parent->parent;
        }
    }
}

[[nodiscard]] std::string timer_value(std::int32_t seconds) {
    if (seconds < 0) return "-";
    if (seconds == 0) return "Now";
    const std::int32_t hours = seconds / 3600;
    const std::int32_t minutes = (seconds / 60) % 60;
    const std::int32_t remainder = seconds % 60;
    const auto two_digits = [](std::int32_t value) {
        return value < 10 ? "0" + std::to_string(value) : std::to_string(value);
    };
    if (hours != 0) {
        return std::to_string(hours) + "h " + two_digits(minutes) + "m " +
            two_digits(remainder) + "s";
    }
    if (minutes != 0) {
        return std::to_string(minutes) + "m " + two_digits(remainder) + "s";
    }
    return std::to_string(remainder) + "s";
}

[[nodiscard]] std::string community_reward_name(community_reward_type type) {
    switch (type) {
        case community_reward_type::experience_boost: return "Experience boost";
        case community_reward_type::double_drop_chance: return "Double drop chance";
        case community_reward_type::double_raid_box_chance: return "Double raid-box chance";
        default: return "Community reward";
    }
}

void replace_all(std::string& value, std::string_view token, std::string_view replacement) {
    std::size_t offset = 0;
    while ((offset = value.find(token, offset)) != std::string::npos) {
        value.replace(offset, token.size(), replacement);
        offset += replacement.size();
    }
}

[[nodiscard]] std::string map_boss_text(const map_boss_state& state) {
    std::string text = state.message_template.view().empty()
        ? "Kill {current}/{target} mobs before next boss"
        : std::string(state.message_template.view());
    const std::string current = std::to_string(state.current);
    const std::string target = std::to_string(state.target);
    replace_all(text, "{current}", current);
    replace_all(text, "{target}", target);
    replace_all(text, "{x}", current);
    replace_all(text, "{y}", target);
    return text;
}

} // namespace

void feature_views::refresh(const server_packet_features& state) {
    if (state.community_quests().revision != community_revision_) {
        rebuild_community_quests(state.community_quests());
    }
    const status_timer_state& timers = state.status_timers();
    std::int64_t elapsed_seconds = 0;
    if (timers.revision != 0 && timers.received_at != std::chrono::steady_clock::time_point{}) {
        elapsed_seconds = std::max<std::int64_t>(0,
            std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - timers.received_at).count());
        const std::int64_t maximum_countdown = std::max({
            std::int64_t{0}, static_cast<std::int64_t>(timers.instant_combat_seconds),
            static_cast<std::int64_t>(timers.act4_raid_seconds),
            static_cast<std::int64_t>(timers.zenas_pvp_seconds),
            static_cast<std::int64_t>(timers.erenia_pvp_seconds),
            static_cast<std::int64_t>(timers.caligor_seconds),
            static_cast<std::int64_t>(timers.amarok_seconds),
            static_cast<std::int64_t>(timers.asgobas_instant_combat_seconds),
            static_cast<std::int64_t>(timers.clol_seconds),
            static_cast<std::int64_t>(timers.fernon_pvp_seconds),
            static_cast<std::int64_t>(timers.fernon_window_seconds),
            static_cast<std::int64_t>(timers.pillar_of_hope_seconds)});
        elapsed_seconds = std::min(elapsed_seconds, maximum_countdown);
    }
    if (timers.revision != timer_revision_ || elapsed_seconds != timer_elapsed_seconds_) {
        status_timer_state projected = timers;
        const auto countdown = [elapsed_seconds](std::int32_t value) {
            if (value < 0) return value;
            return static_cast<std::int32_t>(std::max<std::int64_t>(0, value - elapsed_seconds));
        };
        projected.instant_combat_seconds = countdown(projected.instant_combat_seconds);
        projected.act4_raid_seconds = countdown(projected.act4_raid_seconds);
        projected.zenas_pvp_seconds = countdown(projected.zenas_pvp_seconds);
        projected.erenia_pvp_seconds = countdown(projected.erenia_pvp_seconds);
        projected.caligor_seconds = countdown(projected.caligor_seconds);
        projected.amarok_seconds = countdown(projected.amarok_seconds);
        projected.asgobas_instant_combat_seconds = countdown(
            projected.asgobas_instant_combat_seconds);
        projected.clol_seconds = countdown(projected.clol_seconds);
        projected.fernon_pvp_seconds = countdown(projected.fernon_pvp_seconds);
        projected.fernon_window_seconds = countdown(projected.fernon_window_seconds);
        projected.pillar_of_hope_seconds = countdown(projected.pillar_of_hope_seconds);
        rebuild_status_timers(projected);
        timer_elapsed_seconds_ = elapsed_seconds;
    }
    if (state.specialist_build_sets().revision != specialist_revision_) {
        rebuild_specialist_build_sets(state.specialist_build_sets());
    }
    if (state.gold_eater().revision != gold_revision_) {
        rebuild_gold_eater(state.gold_eater());
    }
    if (state.map_boss().revision != boss_revision_) {
        rebuild_map_boss(state.map_boss());
    }
    if (state.raid_box_drop().revision != raid_box_revision_) {
        rebuild_raid_box_drop(state.raid_box_drop());
    }
    if (state.ftpt().revision != ftpt_revision_) {
        rebuild_ftpt(state.ftpt());
    }
    if (state.battle_pass().revision != battle_pass_revision_) {
        rebuild_battle_pass(state.battle_pass());
    }
    if (state.raid_list().revision != raid_list_revision_) {
        rebuild_raid_list(state.raid_list());
    }
}

void feature_views::clear() noexcept {
    community_quests_.clear();
    status_timers_.clear();
    specialist_build_sets_.clear();
    gold_eater_.clear();
    map_boss_.clear();
    raid_box_drop_.clear();
    ftpt_.clear();
    battle_pass_.clear();
    raid_list_.clear();
    community_revision_ = timer_revision_ = specialist_revision_ =
        gold_revision_ = stale_revision;
    timer_elapsed_seconds_ = std::numeric_limits<std::int64_t>::min();
    boss_revision_ = raid_box_revision_ = ftpt_revision_ = stale_revision;
    battle_pass_revision_ = raid_list_revision_ = stale_revision;
}

void feature_views::rebuild_community_quests(const community_quest_state& state) {
    community_quests_.clear();
    const ui::widget_id window = ui::TntWindow::create(
        community_quests_, {}, {70, 40, 580, 300},
        "Community mission", false, action_toggle_community_quests);

    (void)ui::TntPanel::create(
        community_quests_, window, {8, 31, 564, 29}, true, ui::panel_skin::body);
    (void)ui::TntButton::create(
        community_quests_, window, {11, 33, 92, 25}, "Task List",
        action_community_task_tab, true, true, ui::button_skin::tab_active);
    (void)ui::TntButton::create(
        community_quests_, window, {106, 33, 112, 25}, "My Progress",
        action_community_progress_tab, true, true, ui::button_skin::tab_inactive);

    const ui::widget_id task_body = ui::TntPanel::create(
        community_quests_, window, {8, 63, 564, 229}, true, ui::panel_skin::body);
    const ui::widget_id navigation = ui::TntPanel::create(
        community_quests_, task_body, {8, 8, 174, 213}, true, ui::panel_skin::body);

    const std::size_t row_count = std::min<std::size_t>(state.row_count, 3);
    std::array<ui::widget_id, 3> detail_panels{};
    for (std::size_t index = 0; index < row_count; ++index) {
        const community_quest_row& row = state.rows[index];
        const std::int32_t top = 6 + static_cast<std::int32_t>(index) * 62;
        (void)ui::TntButton::create(
            community_quests_, navigation, {6, top, 162, 58}, "",
            action_community_first_row + static_cast<std::uint32_t>(index),
            true, true, index == 0
                ? ui::button_skin::navigation_active
                : ui::button_skin::navigation_inactive);
        (void)ui::TntLabel::create(
            community_quests_, navigation, {14, top + 8, 146, 19},
            quest_title(row.quest_type),
            true, 0, index == 0 ? text_accent : text_white);
        (void)ui::TntLabel::create(
            community_quests_, navigation, {14, top + 32, 146, 18},
            integer_pair(row.current_value, row.target_value), true, 0,
            row.completed ? text_warm : text_progress);

        const ui::widget_id detail = ui::TntPanel::create(
            community_quests_, task_body, {186, 8, 370, 213}, true,
            ui::panel_skin::body);
        detail_panels[index] = detail;
        (void)ui::TntLabel::create(
            community_quests_, detail, {12, 10, 338, 20},
            quest_title(row.quest_type), true, 0, text_accent);
        (void)ui::TntLabel::create(
            community_quests_, detail, {12, 34, 338, 32},
            "Server-wide objective", true, 0, text_warm);
        (void)ui::TntLabel::create(
            community_quests_, detail, {12, 82, 338, 18},
            integer_pair(row.current_value, row.target_value), true, 0,
            row.completed ? text_warm : text_progress);
        (void)ui::TntGauge::create(
            community_quests_, detail, {12, 104, 338, 12},
            std::clamp(row.current_value, 0, std::max(row.target_value, 1)),
            std::max(row.target_value, 1));
        (void)ui::TntLabel::create(
            community_quests_, detail, {12, 124, 338, 19},
            "Refresh in " + minute_duration(state.remaining_minutes),
            true, 0, text_progress);
        (void)ui::TntLabel::create(
            community_quests_, detail, {58, 158, 292, 21},
            community_reward_name(row.reward_type), true, 0, text_white);
        (void)ui::TntLabel::create(
            community_quests_, detail, {58, 181, 292, 21},
            row.completed ? "Reward active" : "Complete the objective to unlock",
            true, 0, text_warm);
        if (row.reward_buff_card_id > 0) {
            (void)ui::TntBuffSlot::create(
                community_quests_,
                detail,
                {12, 158, 36, 36},
                static_cast<std::uint32_t>(row.reward_buff_card_id));
        }
    }

    if (row_count == 0) {
        const ui::widget_id detail = ui::TntPanel::create(
            community_quests_, task_body, {186, 8, 370, 213}, true,
            ui::panel_skin::body);
        (void)ui::TntLabel::create(
            community_quests_, detail, {12, 92, 338, 29},
            "Waiting for mission data...", true, 0, text_warm);
    }

    mark_subtree_group(community_quests_, task_body, community_task_group);
    for (std::size_t index = 0; index < row_count; ++index) {
        (void)community_quests_.set_visibility_group(
            detail_panels[index],
            static_cast<std::uint8_t>(community_detail_group_base + index));
    }

    const ui::widget_id progress_body = ui::TntPanel::create(
        community_quests_, window, {8, 63, 564, 229}, true, ui::panel_skin::body);
    for (std::size_t index = 0; index < row_count; ++index) {
        const community_quest_row& row = state.rows[index];
        const std::int32_t top = 8 + static_cast<std::int32_t>(index) * 68;
        const ui::widget_id row_panel = ui::TntPanel::create(
            community_quests_, progress_body, {8, top, 548, 62}, true,
            ui::panel_skin::row, index % 2 == 0 ? 0xFFFFFFFFU : 0xFFE8E2D6U);
        (void)ui::TntLabel::create(
            community_quests_, row_panel, {10, 6, 210, 20}, quest_title(row.quest_type),
            true, 0, index == 0 ? text_accent : text_white);
        (void)ui::TntLabel::create(
            community_quests_, row_panel, {226, 6, 300, 20},
            "Personal: " + integer_pair(
                row.personal_contribution_value, row.personal_required_contribution) +
                " (" + std::to_string(row.personal_contribution_percent) + "%)",
            true, 0, text_progress);
        (void)ui::TntGauge::create(
            community_quests_, row_panel, {10, 31, 516, 11},
            std::clamp(row.personal_contribution_value, 0,
                std::max(row.personal_required_contribution, 1)),
            std::max(row.personal_required_contribution, 1));
        (void)ui::TntLabel::create(
            community_quests_, row_panel, {10, 45, 516, 15},
            row.contributed_today ? "Contribution recorded today" : "No contribution recorded today",
            true, 0, row.contributed_today ? text_warm : text_muted);
    }
    if (row_count == 0) {
        (void)ui::TntLabel::create(
            community_quests_, progress_body, {16, 96, 530, 24},
            "Waiting for personal progress...", true, 0, text_warm);
    }
    mark_subtree_group(community_quests_, progress_body, community_progress_group);

    (void)ui::TntIconButton::create(
        community_quests_, {}, {0, 0, 30, 30}, hud_icon_sheet,
        community_icon_states, action_toggle_community_quests, true, true);
    community_revision_ = state.revision;
}

void feature_views::rebuild_status_timers(const status_timer_state& state) {
    status_timers_.clear();
    const bool loading = state.revision == 0;
    // Rows sit at 10 + index * 59 and are 54 tall, inside a body inset 41px from the
    // window and left with a 10px bottom margin. Deriving the height keeps a new row
    // from being clipped off the bottom.
    constexpr std::size_t timer_row_count = 7;
    const std::int32_t window_height =
        loading ? 132 : 115 + static_cast<std::int32_t>(timer_row_count - 1) * 59;
    const ui::widget_id window = ui::TntWindow::create(
        status_timers_, {}, {250, 90, 520, window_height}, "Event timers", false,
        action_toggle_status_timers);
    const ui::widget_id body = ui::TntPanel::create(
        status_timers_, window, {8, 33, 504, window_height - 41}, true,
        ui::panel_skin::body);

    if (loading) {
        (void)ui::TntLabel::create(
            status_timers_, body, {16, 29, 472, 28},
            "Loading timer data...", true, 0, text_warm);
        (void)ui::TntIconButton::create(
            status_timers_, {}, {0, 0, 30, 30}, hud_icon_sheet,
            timer_icon_states, action_toggle_status_timers, true, true);
        timer_revision_ = state.revision;
        return;
    }

    struct timer_row final {
        std::string title;
        std::string detail;
        std::int32_t seconds;
        std::string phase;
    };
    const std::string_view raw_element = state.act4_raid_element.view();
    const bool has_element = !raw_element.empty() && raw_element != "-" &&
        raw_element != "0" && raw_element != "Nothing" && raw_element != "None";
    const int angel_percent = std::clamp(state.act4_angel_percent, 0, 100);
    const int demon_percent = std::clamp(state.act4_demon_percent, 0, 100);
    const bool raid_running = state.act4_raid_seconds >= 0;
    const std::string active_raid = raid_running && has_element
        ? " | " + std::string(angel_percent >= demon_percent ? "Angel: " : "Demon: ") +
            std::string(raw_element)
        : std::string{};
    const std::string act4_detail =
        "Angel " + std::to_string(angel_percent) + "% | Demon " +
        std::to_string(demon_percent) + "%" + active_raid;
    const auto act6_phase = [](std::int32_t timer_state) -> std::string {
        if (timer_state == 2) return "Ends in";
        if (timer_state == 1) return "Opens in";
        return "Not running";
    };
    const auto active_phase = [](std::int32_t seconds, std::string_view value) {
        return seconds < 0 ? std::string{"Not running"} : std::string{value};
    };
    const int fernon_gauge = std::clamp(state.fernon_gauge_percent, 0, 100);
    const std::string fernon_ts_detail = state.fernon_pvp_state == 0
        ? "Gauge " + std::to_string(fernon_gauge) + "% to open"
        : (state.fernon_pvp_state == 1 ? "Opens after the Fernon window" : "Neutral PvP time-space");
    const std::string fernon_window_phase = state.fernon_window_seconds < 0
        ? std::string{"Not running"}
        : std::string{state.fernon_window_open != 0 ? "Closes in" : "Opens in"};
    const std::array<timer_row, timer_row_count> rows{{
        {"Instant Combat", "Next scheduled instance", state.instant_combat_seconds,
         active_phase(state.instant_combat_seconds, "Starts in")},
        {"Pillar of Hope", "Next scheduled instance", state.pillar_of_hope_seconds,
         active_phase(state.pillar_of_hope_seconds, "Starts in")},
        {"Act 4 raid", act4_detail, state.act4_raid_seconds,
         active_phase(state.act4_raid_seconds, "Raid ends in")},
        {"Zenas Time Space",
         state.zenas_pvp_state == 1 ? "Audience phase" : "Angel PvP time-space",
         state.zenas_pvp_seconds, act6_phase(state.zenas_pvp_state)},
        {"Erenia Time Space",
         state.erenia_pvp_state == 1 ? "Audience phase" : "Demon PvP time-space",
         state.erenia_pvp_seconds, act6_phase(state.erenia_pvp_state)},
        {"Fernon Time Space", fernon_ts_detail,
         state.fernon_pvp_seconds, act6_phase(state.fernon_pvp_state)},
        {"Fernon", state.fernon_window_open != 0
             ? "Ancelloan ship gate is open"
             : "Next gate on the Ancelloan ship",
         state.fernon_window_seconds, fernon_window_phase},
    }};

    std::size_t nearest = rows.size();
    std::int32_t nearest_seconds = std::numeric_limits<std::int32_t>::max();
    for (std::size_t index = 0; index < rows.size(); ++index) {
        if (rows[index].seconds >= 0 && rows[index].seconds < nearest_seconds) {
            nearest = index;
            nearest_seconds = rows[index].seconds;
        }
    }
    for (std::size_t index = 0; index < rows.size(); ++index) {
        const std::int32_t top = 10 + static_cast<std::int32_t>(index) * 59;
        const ui::widget_id row = ui::TntPanel::create(
            status_timers_, body, {10, top, 484, 54}, true, ui::panel_skin::row,
            index % 2 == 0 ? 0xFFFFFFFFU : 0xFFE8E2D6U);
        (void)ui::TntPanel::create(
            status_timers_, row, {5, 5, 4, 44}, true, ui::panel_skin::row, 0xFFFFD46AU);
        (void)ui::TntLabel::create(
            status_timers_, row, {15, 5, 315, 20}, rows[index].title,
            true, 0, index == nearest ? text_accent : text_warm);
        (void)ui::TntLabel::create(
            status_timers_, row, {15, 28, 315, 19}, rows[index].detail,
            true, 0, text_muted);
        (void)ui::TntLabel::create(
            status_timers_, row, {340, 4, 130, 25}, timer_value(rows[index].seconds),
            true, 0, rows[index].seconds < 0
                ? text_muted
                : (index == nearest ? text_accent : text_countdown));
        (void)ui::TntLabel::create(
            status_timers_, row, {340, 31, 130, 19}, rows[index].phase,
            true, 0, text_warm);
    }
    (void)ui::TntIconButton::create(
        status_timers_, {}, {0, 0, 30, 30}, hud_icon_sheet,
        timer_icon_states, action_toggle_status_timers, true, true);
    timer_revision_ = state.revision;
}

void feature_views::rebuild_specialist_build_sets(const specialist_build_set_state& state) {
    specialist_build_sets_.clear();
    const std::int32_t first_size = state.active_set == 1 ? 28 : 24;
    const std::int32_t second_size = state.active_set == 2 ? 28 : 24;
    (void)ui::TntButton::create(
        specialist_build_sets_, {}, {0, 0, first_size, first_size}, "1",
        action_select_specialist_set_1,
        true, true, state.active_set == 1
            ? ui::button_skin::specialist_active
            : ui::button_skin::specialist_inactive,
        static_cast<std::uint32_t>(state.transport_id));
    (void)ui::TntButton::create(
        specialist_build_sets_, {}, {0, first_size + 2, second_size, second_size}, "2",
        action_select_specialist_set_2,
        state.second_unlocked, true,
        !state.second_unlocked
            ? ui::button_skin::specialist_locked
            : (state.active_set == 2
                ? ui::button_skin::specialist_active
                : ui::button_skin::specialist_inactive),
        static_cast<std::uint32_t>(state.transport_id));
    specialist_revision_ = state.revision;
}

void feature_views::rebuild_gold_eater(const gold_eater_state& state) {
    gold_eater_.clear();
    const ui::widget_id window = ui::TntWindow::create(
        gold_eater_, {}, {330, 105, 620, 288}, "Fortuna's Wheel", state.active,
        action_gold_eater_close);
    const ui::widget_id cost_panel = ui::TntPanel::create(
        gold_eater_, window, {16, 34, 588, 36}, state.active,
        ui::panel_skin::body);
    (void)ui::TntLabel::create(
        gold_eater_, cost_panel, {12, 7, 564, 22},
        "Cost : " + grouped_integer(state.spin_cost) + " gold",
        state.active, 0, text_accent);

    constexpr std::int32_t reel_width = 588;
    constexpr std::int32_t reel_height = 94;
    constexpr std::int32_t slot_size = 52;
    constexpr std::int32_t slot_pitch = 62;
    constexpr std::int32_t reel_center = (reel_width - slot_size) / 2;
    const ui::widget_id reel = ui::TntPanel::create(
        gold_eater_, window, {16, 80, reel_width, reel_height}, state.active,
        ui::panel_skin::body, 0, gold_reel_metadata(state));
    (void)ui::TntPanel::create(
        gold_eater_, reel, {reel_center - 6, 8, slot_size + 12, reel_height - 16},
        state.active, ui::panel_skin::frame, 0xFFFFC24BU);

    for (std::size_t index = 0; index < state.reward_count; ++index) {
        const gold_eater_reward& reward = state.rewards[index];
        const std::size_t centered_index = state.phase == gold_eater_phase::delivered
            ? state.selected_index
            : 0U;
        std::int32_t offset =
            (static_cast<std::int32_t>(index) -
             static_cast<std::int32_t>(centered_index)) * slot_pitch;
        const std::int32_t span = static_cast<std::int32_t>(state.reward_count) * slot_pitch;
        if (span > 0) {
            const double wrapped = static_cast<double>(offset) -
                std::floor((static_cast<double>(offset) + span / 2.0) / span) * span;
            offset = static_cast<std::int32_t>(wrapped);
        }
        (void)ui::TntIconSlot::create(
            gold_eater_, reel, {reel_center + offset, 25, slot_size, slot_size},
            reward.item_vnum, reward.amount);
    }

    std::string status;
    if (state.phase == gold_eater_phase::spinning) {
        status = "The wheel is spinning...";
    } else if (state.phase == gold_eater_phase::delivered &&
               state.selected_index < state.reward_count) {
        status = "Reward delivered.";
    } else {
        status = "Spin the wheel and stop the winning reward on the selector.";
    }
    const std::uint32_t reward_label_metadata =
        state.phase == gold_eater_phase::delivered &&
            state.selected_index < state.reward_count
        ? gold_reward_label_magic |
            (state.rewards[state.selected_index].item_vnum & 0x0000FFFFU)
        : 0U;
    (void)ui::TntLabel::create(
        gold_eater_, window, {20, 188, 580, 24}, std::move(status),
        state.active, reward_label_metadata, text_warm);
    const bool ready = state.phase == gold_eater_phase::ready ||
        state.phase == gold_eater_phase::delivered;
    (void)ui::TntButton::create(
        gold_eater_, window, {230, 226, 160, 36}, ready ? "Spin" : "Please wait",
        action_gold_eater_spin, ready, state.active);
    gold_revision_ = state.revision;
}

void feature_views::rebuild_map_boss(const map_boss_state& state) {
    map_boss_.clear();
    const ui::widget_id panel = ui::TntPanel::create(map_boss_, {}, {0, 0, 260, 32}, state.visible);
    (void)ui::TntLabel::create(
        map_boss_, panel, {7, 5, 246, 20}, map_boss_text(state),
        state.visible);
    boss_revision_ = state.revision;
}

void feature_views::rebuild_raid_box_drop(const raid_box_drop_state& state) {
    raid_box_drop_.clear();
    const std::size_t visible_rows = std::min<std::size_t>(state.row_count, 8);
    const ui::widget_id window = ui::TntWindow::create(
        raid_box_drop_, {}, {450, 150, 390, 80 + static_cast<std::int32_t>(visible_rows) * 44},
        "Raid box drops", state.available);
    for (std::size_t index = 0; index < visible_rows; ++index) {
        const raid_box_drop_row& row = state.rows[index];
        const std::int32_t top = 34 + static_cast<std::int32_t>(index) * 44;
        (void)ui::TntIconSlot::create(
            raid_box_drop_, window, {12, top, 36, 36},
            static_cast<std::uint32_t>(std::max(row.item_vnum, 0)),
            static_cast<std::uint32_t>(std::max(row.amount, 0)));
        (void)ui::TntLabel::create(
            raid_box_drop_, window, {60, top + 8, 220, 20},
            "#" + std::to_string(row.item_vnum) + " - " +
                std::to_string(row.chance_basis_points / 100) + "%");
    }
    raid_box_revision_ = state.revision;
}

void feature_views::rebuild_ftpt(const ftpt_state& state) {
    ftpt_.clear();
    const ui::widget_id panel = ui::TntPanel::create(ftpt_, {}, {280, 24, 240, 34}, state.holy_style);
    (void)ui::TntGauge::create(
        ftpt_, panel, {8, 8, 176, 18}, state.current, state.maximum, state.holy_style);
    (void)ui::TntLabel::create(
        ftpt_, panel, {188, 7, 48, 20}, integer_pair(state.current, state.maximum), state.holy_style);
    ftpt_revision_ = state.revision;
}

void feature_views::rebuild_battle_pass(const battle_pass_state& state) {
    battle_pass_.clear();
    const std::size_t mission_count = std::min(
        state.mission_count,
        contracts::battle_pass::override_catalog_capacity);
    // This tree is a bounded transport catalog consumed by the in-process
    // stock-row hook; it is never rendered as a second Battle Pass window.
    // One hidden root plus one label per mission keeps all scrollable mission
    // IDs under the 128-record UI wire limit.
    const ui::widget_id catalog = ui::TntPanel::create(
        battle_pass_, {}, {0, 0, 1, 1}, false);
    for (std::size_t index = 0; index < mission_count; ++index) {
        const battle_pass_mission& mission = state.missions[index];
        std::string title = render_battle_pass_description(mission);
        if (title.empty()) {
            title = "Mission #" + std::to_string(mission.select_id);
        }
        const std::uint32_t metadata = contracts::battle_pass::override_metadata_tag |
            (static_cast<std::uint32_t>(
                static_cast<std::uint16_t>(mission.select_id)) &
             contracts::battle_pass::override_select_id_mask);
        (void)ui::TntLabel::create(
            battle_pass_, catalog, {0, 0, 1, 1}, std::move(title), false, metadata);
    }
    battle_pass_revision_ = state.revision;
}

void feature_views::rebuild_raid_list(const raid_list_state& state) {
    raid_list_.clear();
    if (state.revision == 0) {
        raid_list_revision_ = 0;
        return;
    }
    constexpr std::size_t maximum_visible_rows = 12;
    if (state.active_is_publish) {
        if (state.active_page >= state.publish_page_count) return;
        const raid_publish_page& page = state.publish_pages[state.active_page];
        const std::size_t count = std::min(page.entry_count, maximum_visible_rows);
        const ui::widget_id window = ui::TntWindow::create(
            raid_list_, {}, {300, 100, 510, 70 + static_cast<std::int32_t>(count) * 28},
            "Published raids", true);
        for (std::size_t index = 0; index < count; ++index) {
            const raid_publish_entry& entry = page.entries[index];
            (void)ui::TntLabel::create(
                raid_list_, window,
                {16, 34 + static_cast<std::int32_t>(index) * 28, 470, 20},
                std::string(entry.leader_name.view()) + " - " +
                    std::to_string(entry.member_count) + " members");
        }
    } else {
        if (state.active_page >= state.page_count) return;
        const raid_list_page& page = state.pages[state.active_page];
        const std::size_t count = std::min(page.entry_count, maximum_visible_rows);
        const ui::widget_id window = ui::TntWindow::create(
            raid_list_, {}, {300, 100, 510, 70 + static_cast<std::int32_t>(count) * 28},
            "Raid list", true);
        for (std::size_t index = 0; index < count; ++index) {
            const raid_list_entry& entry = page.entries[index];
            (void)ui::TntLabel::create(
                raid_list_, window,
                {16, 34 + static_cast<std::int32_t>(index) * 28, 470, 20},
                std::string(entry.name.view()) + "  Lv." +
                    std::to_string(entry.minimum_level) + "-" +
                    std::to_string(entry.maximum_level));
        }
    }
    raid_list_revision_ = state.revision;
}

} // namespace arcane::host
