#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace arcane::host {

template <std::size_t Capacity>
struct fixed_text final {
    std::array<char, Capacity> bytes{};
    std::size_t size = 0;

    [[nodiscard]] bool assign(std::string_view value) noexcept {
        if (value.size() >= bytes.size()) {
            return false;
        }
        std::copy(value.begin(), value.end(), bytes.begin());
        size = value.size();
        bytes[size] = '\0';
        return true;
    }

    void clear() noexcept {
        bytes.fill('\0');
        size = 0;
    }

    [[nodiscard]] std::string_view view() const noexcept { return {bytes.data(), size}; }
};

enum class community_quest_type : std::int32_t {
    unknown = 0,
    kill_monsters = 1,
    complete_quests = 2,
    complete_raids = 3,
};

enum class community_reward_type : std::int32_t {
    unknown = 0,
    experience_boost = 1,
    double_drop_chance = 2,
    double_raid_box_chance = 3,
};

struct community_quest_row final {
    community_quest_type quest_type = community_quest_type::unknown;
    std::int32_t current_value = 0;
    std::int32_t target_value = 0;
    bool completed = false;
    bool contributed_today = false;
    bool active_buff = false;
    std::int32_t personal_contribution_value = 0;
    std::int32_t personal_required_contribution = 0;
    std::int32_t personal_contribution_percent = 0;
    community_reward_type reward_type = community_reward_type::unknown;
    std::int32_t reward_value = 0;
    std::int32_t reward_buff_card_id = 0;
};

struct community_quest_state final {
    static constexpr std::size_t maximum_rows = 32;
    std::int32_t remaining_minutes = 0;
    std::array<community_quest_row, maximum_rows> rows{};
    std::size_t row_count = 0;
    std::uint64_t revision = 0;
};

struct status_timer_state final {
    std::int32_t instant_combat_seconds = -1;
    std::int32_t act4_angel_percent = 0;
    std::int32_t act4_demon_percent = 0;
    fixed_text<32> act4_raid_element{};
    std::int32_t act4_raid_seconds = -1;
    std::int32_t zenas_pvp_state = 0;
    std::int32_t zenas_pvp_seconds = -1;
    std::int32_t erenia_pvp_state = 0;
    std::int32_t erenia_pvp_seconds = -1;
    std::int32_t caligor_seconds = -1;
    std::int32_t amarok_seconds = -1;
    std::int32_t asgobas_instant_combat_seconds = -1;
    std::int32_t clol_seconds = -1;
    std::int32_t fernon_pvp_state = 0;
    std::int32_t fernon_pvp_seconds = -1;
    std::int32_t fernon_gauge_percent = 0;
    std::int32_t fernon_window_open = 0;
    std::int32_t fernon_window_seconds = -1;
    std::int32_t pillar_of_hope_seconds = -1;
    std::chrono::steady_clock::time_point received_at{};
    std::uint64_t revision = 0;
};

struct specialist_build_set_state final {
    std::uint32_t active_set = 1;
    bool success = false;
    bool second_unlocked = true;
    std::uint64_t transport_id = 0;
    std::uint64_t revision = 0;
};

struct gold_eater_reward final {
    std::uint32_t item_vnum = 0;
    std::uint32_t amount = 0;
    std::uint32_t tier = 0;
    bool selected = false;
};

enum class gold_eater_phase : std::uint8_t { inactive, ready, spinning, delivered };

struct gold_eater_state final {
    static constexpr std::size_t maximum_rewards = 10;
    bool active = false;
    std::uint32_t spin_cost = 0;
    std::array<gold_eater_reward, maximum_rewards> rewards{};
    std::size_t reward_count = 0;
    std::size_t selected_index = 0;
    gold_eater_phase phase = gold_eater_phase::inactive;
    std::uint64_t revision = 0;
};

struct map_boss_state final {
    bool visible = false;
    std::int32_t current = 0;
    std::int32_t target = 0;
    fixed_text<256> message_template{};
    std::uint64_t revision = 0;
};

struct raid_box_drop_row final {
    std::int32_t item_vnum = 0;
    std::int32_t amount = 0;
    std::int32_t upgrade = 0;
    std::int32_t chance_basis_points = 0;
};

struct raid_box_drop_state final {
    static constexpr std::size_t maximum_rows = 32;
    bool available = false;
    std::int32_t box_vnum = 0;
    std::int32_t minimum_rolls = 0;
    std::int32_t maximum_rolls = 0;
    std::array<raid_box_drop_row, maximum_rows> rows{};
    std::size_t row_count = 0;
    std::uint64_t revision = 0;
};

struct ftpt_state final {
    bool holy_style = false;
    std::int32_t current = 0;
    std::int32_t maximum = 100;
    std::uint64_t revision = 0;
};

enum class connection_phase : std::uint8_t {
    disconnected,
    authenticating,
    world,
};

struct connection_state final {
    connection_phase phase = connection_phase::disconnected;
    std::uint64_t revision = 0;
};

enum class battle_pass_mission_state : std::uint8_t {
    locked,
    unavailable,
    in_progress,
    completed,
    expired,
};

struct battle_pass_mission final {
    std::int16_t select_id = 0;
    std::int16_t mission_type = 0;
    std::int16_t mission_group = 0;
    battle_pass_mission_state state = battle_pass_mission_state::unavailable;
    std::int32_t current = 0;
    std::int32_t target = 0;
    std::int32_t parameter_value = 0;
    fixed_text<96> parameter_text{};
    bool parameter_is_text = false;
    std::int32_t auxiliary_icon = 0;
    std::int32_t raw_status = 0;
    std::int32_t auxiliary_variant = 0;
};

struct battle_pass_reward final {
    std::int16_t page = 0;
    std::uint16_t free_item_vnum = 0;
    std::int16_t free_item_count = 0;
    std::int16_t free_state = 0;
    std::uint16_t premium_item_vnum = 0;
    std::int16_t premium_item_count = 0;
    std::int16_t premium_state = 0;
    std::int16_t row_style = 0;
};

struct battle_pass_state final {
    static constexpr std::size_t maximum_missions = 64;
    static constexpr std::size_t maximum_rewards = 64;
    static constexpr std::size_t maximum_auxiliary_values = 64;
    bool panel_enabled = false;
    bool premium_track = false;
    std::int32_t points = 0;
    std::int32_t bar_maximum = 0;
    std::int32_t header_minutes = -1;
    std::int32_t auxiliary_mode = 0;
    std::array<battle_pass_mission, maximum_missions> missions{};
    std::size_t mission_count = 0;
    std::array<battle_pass_reward, maximum_rewards> rewards{};
    std::size_t reward_count = 0;
    std::array<std::int16_t, maximum_auxiliary_values> auxiliary_values{};
    std::size_t auxiliary_count = 0;
    std::uint64_t revision = 0;
};

enum class raid_list_header : std::uint8_t {
    standard,
    standard_hd,
    family,
    family_hd,
    sky,
    variant,
    sky_variant,
};

struct raid_list_entry final {
    std::int32_t minimum_level = 0;
    std::int32_t maximum_level = 0;
    std::int32_t visual_primary = 0;
    std::int32_t visual_secondary = 0;
    fixed_text<64> name{};
    std::int32_t visual_tertiary = 0;
    std::int32_t raid_id = 0;
    std::int32_t member_count = 0;
};

struct raid_list_page final {
    static constexpr std::size_t maximum_entries = 40;
    raid_list_header header = raid_list_header::standard;
    std::int32_t filter_start = 0;
    std::int32_t filter_end = 0;
    std::int32_t raid_type = 0;
    std::array<raid_list_entry, maximum_entries> entries{};
    std::size_t entry_count = 0;
};

struct raid_publish_entry final {
    std::int32_t raid_type = 0;
    std::int32_t minimum_level = 0;
    std::int32_t maximum_level = 0;
    fixed_text<64> leader_name{};
    std::int32_t leader_level = 0;
    std::int32_t leader_morph = 0;
    std::int32_t leader_class = 0;
    std::int32_t leader_gender = 0;
    std::int32_t member_count = 0;
    std::int32_t leader_hero_level = 0;
};

struct raid_publish_page final {
    static constexpr std::size_t maximum_entries = 40;
    std::int32_t page_type = 0;
    std::array<raid_publish_entry, maximum_entries> entries{};
    std::size_t entry_count = 0;
};

struct raid_list_state final {
    static constexpr std::size_t maximum_pages = 32;
    static constexpr std::size_t maximum_publish_pages = 16;
    std::array<raid_list_page, maximum_pages> pages{};
    std::size_t page_count = 0;
    std::array<raid_publish_page, maximum_publish_pages> publish_pages{};
    std::size_t publish_page_count = 0;
    std::size_t active_page = 0;
    bool active_is_publish = false;
    std::uint64_t revision = 0;
};

struct target_block final {
    std::int32_t visual_type = 0;
    std::int32_t entity_id = 0;
};

struct rank_icon final {
    std::int32_t character_id = 0;
    std::uint16_t image_id = 0;
};

class server_packet_features final {
public:
    void dispatch(std::string_view packet) noexcept;
    void dispatch_sent(std::string_view packet) noexcept;
    void clear_world_state() noexcept;
    void on_connection_closed() noexcept;

    [[nodiscard]] const community_quest_state& community_quests() const noexcept { return community_quests_; }
    [[nodiscard]] const status_timer_state& status_timers() const noexcept { return status_timers_; }
    [[nodiscard]] const specialist_build_set_state& specialist_build_sets() const noexcept { return specialist_build_sets_; }
    [[nodiscard]] const gold_eater_state& gold_eater() const noexcept { return gold_eater_; }
    [[nodiscard]] const map_boss_state& map_boss() const noexcept { return map_boss_; }
    [[nodiscard]] const raid_box_drop_state& raid_box_drop() const noexcept { return raid_box_drop_; }
    [[nodiscard]] const ftpt_state& ftpt() const noexcept { return ftpt_; }
    [[nodiscard]] const connection_state& connection() const noexcept { return connection_; }
    [[nodiscard]] const battle_pass_state& battle_pass() const noexcept { return battle_pass_; }
    [[nodiscard]] const raid_list_state& raid_list() const noexcept { return raid_list_; }

    [[nodiscard]] std::span<const target_block> target_blocks() const noexcept {
        return {target_blocks_.data(), target_block_count_};
    }
    [[nodiscard]] std::span<const std::int32_t> talkable_guards() const noexcept {
        return {talkable_guards_.data(), talkable_guard_count_};
    }
    [[nodiscard]] std::span<const rank_icon> rank_icons() const noexcept {
        return {rank_icons_.data(), rank_icon_count_};
    }
    [[nodiscard]] std::uint64_t target_block_revision() const noexcept {
        return target_block_revision_;
    }
    [[nodiscard]] std::uint64_t talkable_guard_revision() const noexcept {
        return talkable_guard_revision_;
    }
    [[nodiscard]] std::uint64_t rank_icon_revision() const noexcept {
        return rank_icon_revision_;
    }

    [[nodiscard]] bool target_blocked(std::int32_t visual_type, std::int32_t entity_id) const noexcept;
    [[nodiscard]] bool guard_talkable(std::int32_t entity_id) const noexcept;
    [[nodiscard]] std::uint16_t rank_icon_for(std::int32_t character_id) const noexcept;

private:
    void dispatch_community_quests(std::string_view packet) noexcept;
    void dispatch_status_timers(std::string_view packet) noexcept;
    void dispatch_specialist_build_sets(std::string_view packet) noexcept;
    void dispatch_gold_eater(std::string_view packet) noexcept;
    void dispatch_map_boss(std::string_view packet) noexcept;
    void dispatch_raid_box_drop(std::string_view packet) noexcept;
    void dispatch_ftpt(std::string_view packet) noexcept;
    void dispatch_target_block(std::string_view packet) noexcept;
    void dispatch_guard_talk(std::string_view packet) noexcept;
    void dispatch_rank_icon(std::string_view packet) noexcept;
    void dispatch_battle_pass(std::string_view packet) noexcept;
    void dispatch_raid_list(std::string_view packet) noexcept;
    void clear_map_interaction_state(bool clear_rank_icons) noexcept;

    community_quest_state community_quests_{};
    status_timer_state status_timers_{};
    specialist_build_set_state specialist_build_sets_{};
    gold_eater_state gold_eater_{};
    map_boss_state map_boss_{};
    raid_box_drop_state raid_box_drop_{};
    ftpt_state ftpt_{};
    connection_state connection_{};
    battle_pass_state battle_pass_{};
    raid_list_state raid_list_{};
    std::array<target_block, 256> target_blocks_{};
    std::size_t target_block_count_ = 0;
    std::uint64_t target_block_revision_ = 0;
    std::array<std::int32_t, 256> talkable_guards_{};
    std::size_t talkable_guard_count_ = 0;
    std::uint64_t talkable_guard_revision_ = 0;
    std::array<rank_icon, 256> rank_icons_{};
    std::size_t rank_icon_count_ = 0;
    std::uint64_t rank_icon_revision_ = 0;
};

} // namespace arcane::host
