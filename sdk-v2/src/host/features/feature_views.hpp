#pragma once

#include <cstdint>
#include <limits>

#include <arcane/ui/components.hpp>

#include "server_packet_features.hpp"

namespace arcane::host {

class feature_views final {
public:
    void refresh(const server_packet_features& state);
    void clear() noexcept;

    [[nodiscard]] const ui::tree& community_quests() const noexcept { return community_quests_; }
    [[nodiscard]] const ui::tree& status_timers() const noexcept { return status_timers_; }
    [[nodiscard]] const ui::tree& specialist_build_sets() const noexcept { return specialist_build_sets_; }
    [[nodiscard]] const ui::tree& gold_eater() const noexcept { return gold_eater_; }
    [[nodiscard]] const ui::tree& map_boss() const noexcept { return map_boss_; }
    [[nodiscard]] const ui::tree& raid_box_drop() const noexcept { return raid_box_drop_; }
    [[nodiscard]] const ui::tree& ftpt() const noexcept { return ftpt_; }
    [[nodiscard]] const ui::tree& battle_pass() const noexcept { return battle_pass_; }
    [[nodiscard]] const ui::tree& raid_list() const noexcept { return raid_list_; }

private:
    void rebuild_community_quests(const community_quest_state& state);
    void rebuild_status_timers(const status_timer_state& state);
    void rebuild_specialist_build_sets(const specialist_build_set_state& state);
    void rebuild_gold_eater(const gold_eater_state& state);
    void rebuild_map_boss(const map_boss_state& state);
    void rebuild_raid_box_drop(const raid_box_drop_state& state);
    void rebuild_ftpt(const ftpt_state& state);
    void rebuild_battle_pass(const battle_pass_state& state);
    void rebuild_raid_list(const raid_list_state& state);

    ui::tree community_quests_{};
    ui::tree status_timers_{};
    ui::tree specialist_build_sets_{};
    ui::tree gold_eater_{};
    ui::tree map_boss_{};
    ui::tree raid_box_drop_{};
    ui::tree ftpt_{};
    ui::tree battle_pass_{};
    ui::tree raid_list_{};
    static constexpr std::uint64_t stale_revision = ~std::uint64_t{0};
    std::uint64_t community_revision_ = stale_revision;
    std::uint64_t timer_revision_ = stale_revision;
    std::int64_t timer_elapsed_seconds_ = std::numeric_limits<std::int64_t>::min();
    std::uint64_t specialist_revision_ = stale_revision;
    std::uint64_t gold_revision_ = stale_revision;
    std::uint64_t boss_revision_ = stale_revision;
    std::uint64_t raid_box_revision_ = stale_revision;
    std::uint64_t ftpt_revision_ = stale_revision;
    std::uint64_t battle_pass_revision_ = stale_revision;
    std::uint64_t raid_list_revision_ = stale_revision;
};

} // namespace arcane::host
