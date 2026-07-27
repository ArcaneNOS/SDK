#include <iostream>
#include <string_view>

#include "server_packet_features.hpp"

namespace {

bool expect(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
    }
    return condition;
}

} // namespace

int main() {
    arcane::host::server_packet_features features;

    features.dispatch("cqst 60 1 1 10 20 0 1 0 2 50 5024 5 10 50");
    const auto& quests = features.community_quests();
    if (!expect(quests.remaining_minutes == 60 && quests.row_count == 1,
                "community quest snapshot") ||
        !expect(quests.rows[0].personal_contribution_percent == 50 &&
                    quests.rows[0].reward_buff_card_id == 5024,
                "community quest extended row")) {
        return 1;
    }

    features.dispatch(
        "arc_tmr 180 20 80 Hatus 900 2 1500 1 2700 600 720 300 45");
    const auto& timers = features.status_timers();
    if (!expect(timers.instant_combat_seconds == 180 && timers.act4_raid_element.view() == "Hatus",
                "status timer snapshot") ||
        !expect(timers.caligor_seconds == 600 && timers.amarok_seconds == 720 &&
                    timers.asgobas_instant_combat_seconds == 300 &&
                    timers.clol_seconds == 45,
                "extended status timer snapshot") ||
        !expect(timers.fernon_pvp_state == 0 && timers.fernon_pvp_seconds == -1 &&
                    timers.fernon_gauge_percent == 0 && timers.fernon_window_open == 0 &&
                    timers.fernon_window_seconds == -1,
                "legacy status timer keeps fernon defaults")) {
        return 1;
    }

    features.dispatch(
        "arc_tmr 180 20 80 Hatus 900 2 1500 1 2700 600 720 300 45 1 1530 40 1 1800");
    const auto& fernon_timers = features.status_timers();
    if (!expect(fernon_timers.fernon_pvp_state == 1 && fernon_timers.fernon_pvp_seconds == 1530 &&
                    fernon_timers.fernon_gauge_percent == 40 &&
                    fernon_timers.fernon_window_open == 1 &&
                    fernon_timers.fernon_window_seconds == 1800,
                "fernon status timer snapshot")) {
        return 1;
    }

    // An 18-field payload predates Pillar of Hope, so its row stays inactive.
    if (!expect(fernon_timers.pillar_of_hope_seconds == -1,
                "status timer without pillar of hope keeps its default")) {
        return 1;
    }

    features.dispatch(
        "arc_tmr 180 20 80 Hatus 900 2 1500 1 2700 600 720 300 45 1 1530 40 1 1800 4140");
    const auto& pillar_timers = features.status_timers();
    if (!expect(pillar_timers.pillar_of_hope_seconds == 4140 &&
                    pillar_timers.fernon_window_seconds == 1800 &&
                    pillar_timers.instant_combat_seconds == 180,
                "pillar of hope status timer snapshot")) {
        return 1;
    }

    features.dispatch("arc_spset 2 1 1 100002");
    const auto& sets = features.specialist_build_sets();
    if (!expect(sets.active_set == 2 && sets.success && sets.second_unlocked &&
                    sets.transport_id == 100002,
                "specialist set status")) {
        return 1;
    }

    features.dispatch("gest 250");
    features.dispatch("geres 0 250 1 101 2 3");
    const auto& eater = features.gold_eater();
    if (!expect(eater.active && eater.reward_count == 1 && eater.rewards[0].selected &&
                    eater.rewards[0].item_vnum == 101,
                "gold eater result")) {
        return 1;
    }
    features.dispatch("gefin");
    if (!expect(features.gold_eater().phase == arcane::host::gold_eater_phase::delivered,
                "gold eater completion")) {
        return 1;
    }

    features.dispatch("ark_boss 3 12 Defeat {current}/{target} monsters");
    if (!expect(features.map_boss().visible && features.map_boss().current == 3 &&
                    features.map_boss().target == 12,
                "map boss state")) {
        return 1;
    }

    features.dispatch("rbxdrop 9877 1 3 2 4779.1.0.2500 1024.5.7.625");
    const auto& drops = features.raid_box_drop();
    if (!expect(drops.available && drops.row_count == 2 &&
                    drops.rows[1].upgrade == 7 && drops.rows[0].chance_basis_points == 2500,
                "raid box drop snapshot")) {
        return 1;
    }

    features.dispatch("ftpt 2 150 3000");
    if (!expect(features.ftpt().holy_style && features.ftpt().current == 150 &&
                    features.ftpt().maximum == 3000,
                "FT/PT dynamic maximum")) {
        return 1;
    }

    features.dispatch(
        "bpm 1 1 100 3 4 "
        "5 10 1 3 10 txt_Kill%20mobs 20 0 2 0 0 0");
    features.dispatch("bpp 1 50 1 1 101 2 202 3 1 0 0");
    features.dispatch("bpt 986 -998");
    const auto& battle_pass = features.battle_pass();
    if (!expect(battle_pass.mission_count == 1 && battle_pass.panel_enabled &&
                    battle_pass.missions[0].parameter_text.view() == "Kill mobs" &&
                    battle_pass.missions[0].state ==
                        arcane::host::battle_pass_mission_state::completed,
                "battle pass mission snapshot") ||
        !expect(battle_pass.reward_count == 1 && battle_pass.points == 50 &&
                    battle_pass.rewards[0].free_item_vnum == 101,
                "battle pass reward snapshot")) {
        return 1;
    }

    features.dispatch("rdlst 80 99 901 80.99.4.0.Fizo.0.0.15.");
    const auto& raid_list = features.raid_list();
    if (!expect(raid_list.page_count == 1 && !raid_list.active_is_publish &&
                    raid_list.pages[0].entries[0].name.view() == "Fizo" &&
                    raid_list.pages[0].entries[0].raid_id == 9'090'100,
                "raid list page snapshot")) {
        return 1;
    }
    features.dispatch("rl 42 42.50.80.Leader.99.1.2.0.12.40");
    if (!expect(features.raid_list().active_is_publish &&
                    features.raid_list().publish_pages[0].entries[0].leader_name.view() == "Leader",
                "raid publish page snapshot")) {
        return 1;
    }

    features.dispatch_sent("NoS0577 1 2 3");
    if (!expect(features.connection().phase == arcane::host::connection_phase::authenticating,
                "connection authenticating state")) {
        return 1;
    }
    features.dispatch("NsTeST 1");
    if (!expect(features.connection().phase == arcane::host::connection_phase::world,
                "connection world state")) {
        return 1;
    }

    features.dispatch("arc_tblk 3 2000 1");
    features.dispatch("arc_gtalk 2000 1");
    features.dispatch("ark_ico 42 40057");
    if (!expect(features.target_blocked(3, 2000), "target block add") ||
        !expect(features.guard_talkable(2000), "guard talk add") ||
        !expect(features.rank_icon_for(42) == 40057, "rank icon add")) {
        return 1;
    }
    features.dispatch("c_map 1 1 1");
    if (!expect(!features.target_blocked(3, 2000) && !features.guard_talkable(2000) &&
                    features.rank_icon_for(42) == 40057,
                "c_map clears map interactions but preserves join-time rank icons")) {
        return 1;
    }
    features.dispatch("arc_tblk 3 2000 1");
    features.dispatch("arc_gtalk 2000 1");
    features.dispatch("mapclear");
    if (!expect(!features.target_blocked(3, 2000) && !features.guard_talkable(2000) &&
                    features.rank_icon_for(42) == 0 && !features.map_boss().visible,
                "world transition cleanup")) {
        return 1;
    }

    features.dispatch("arc_tblk 3 2000 1");
    features.dispatch("arc_gtalk 2000 1");
    features.dispatch("ark_ico 42 40057");
    const std::uint64_t target_revision = features.target_block_revision();
    const std::uint64_t guard_revision = features.talkable_guard_revision();
    const std::uint64_t rank_revision = features.rank_icon_revision();
    const std::uint64_t connection_revision = features.connection().revision;

    features.on_connection_closed();
    if (!expect(features.connection().phase == arcane::host::connection_phase::disconnected &&
                    features.connection().revision == connection_revision + 1,
                "connection close state") ||
        !expect(features.community_quests().row_count == 0 &&
                    features.status_timers().act4_raid_element.view().empty() &&
                    features.specialist_build_sets().transport_id == 0,
                "connection close clears general models") ||
        !expect(!features.gold_eater().active && features.raid_box_drop().row_count == 0 &&
                    features.ftpt().maximum == 100 &&
                    features.battle_pass().mission_count == 0 &&
                    features.raid_list().page_count == 0,
                "connection close clears feature models") ||
        !expect(features.target_blocks().empty() && features.talkable_guards().empty() &&
                    features.rank_icons().empty() && !features.map_boss().visible,
                "connection close clears native snapshots") ||
        !expect(features.target_block_revision() == target_revision + 1 &&
                    features.talkable_guard_revision() == guard_revision + 1 &&
                    features.rank_icon_revision() == rank_revision + 1,
                "connection close advances snapshot revisions")) {
        return 1;
    }
    return 0;
}
