#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>

#include <arcane/contracts/battle_pass_contract.hpp>
#include <arcane/ipc/protocol.hpp>
#include <arcane/state/native_state_wire.hpp>
#include <arcane/ui/tnt_widgets.hpp>
#include <arcane/ui/wire.hpp>

#include "feature_registry.hpp"
#include "host_configuration.hpp"

namespace {

[[nodiscard]] bool expect(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
    }
    return condition;
}

[[nodiscard]] arcane::ipc::event_payload packet_event(std::string_view packet) {
    arcane::ipc::event_payload event{};
    event.type = arcane::ipc::event_type::packet_received;
    event.feature = arcane::ipc::feature_id::packet_bridge;
    event.data_size = static_cast<std::uint32_t>(packet.size());
    std::memcpy(event.data.data(), packet.data(), packet.size());
    return event;
}

[[nodiscard]] arcane::ipc::event_payload action_event(
    arcane::ipc::feature_id feature,
    std::uint32_t action,
    std::uint32_t argument = 0) {
    struct payload final {
        std::uint32_t action;
        std::uint32_t argument;
    };
    const payload data{action, argument};
    arcane::ipc::event_payload event{};
    event.type = arcane::ipc::event_type::native_action;
    event.feature = feature;
    event.data_size = sizeof(data);
    std::memcpy(event.data.data(), &data, sizeof(data));
    return event;
}

[[nodiscard]] std::string_view command_text(const arcane::ipc::command_payload& command) {
    return {
        reinterpret_cast<const char*>(command.data.data()),
        command.data_size};
}

template <typename Sample>
[[nodiscard]] arcane::ipc::event_payload state_event(
    arcane::ipc::feature_id feature,
    const Sample& sample) {
    arcane::ipc::event_payload event{};
    event.type = arcane::ipc::event_type::state_sample;
    event.feature = feature;
    event.data_size = sizeof(sample);
    std::memcpy(event.data.data(), &sample, sizeof(sample));
    return event;
}

} // namespace

int main() {
    bool passed = true;

    arcane::host::host_configuration configuration;
    passed &= expect(
        arcane::host::parse_configuration_text(
            "[features.community_quests]\n"
            "enabled = false\n"
            "[features.discord]\n"
            "enabled = true\n"
            "application_id = 123456789\n"
            "[addons.ranked_widget]\n"
            "enabled = false\n",
            configuration),
        "bounded host configuration must parse known feature toggles");
    passed &= expect(
        !configuration.enabled(arcane::ipc::feature_id::community_quests),
        "configuration must disable the selected feature");
    passed &= expect(
        configuration.discord_application_id() == 123456789,
        "configuration must preserve the Discord application id");
    passed &= expect(
        !arcane::host::parse_configuration_text(
            "[features.community_quests]\nenabled = maybe\n",
            configuration),
        "invalid known booleans must be rejected");

    arcane::host::feature_registry configured_features(configuration);
    const arcane::host::feature_status* disabled_quests = configured_features.find(
        arcane::ipc::feature_id::community_quests);
    const arcane::host::feature_status* available_standard_info = configured_features.find(
        arcane::ipc::feature_id::standard_info);
    const arcane::host::feature_status* disabled_reputation = configured_features.find(
        arcane::ipc::feature_id::reputation_icons);
    passed &= expect(
        disabled_quests != nullptr && disabled_quests->available && !disabled_quests->enabled,
        "configuration must gate an implemented feature");
    passed &= expect(
        available_standard_info != nullptr && available_standard_info->available &&
            available_standard_info->enabled,
        "implemented standard-info reconciliation must remain available");
    passed &= expect(
        disabled_reputation != nullptr && disabled_reputation->available &&
            !disabled_reputation->enabled,
        "ranked-widget configuration must gate the shared reputation renderer path");

    arcane::ui::tree tree;
    const arcane::ui::widget_id window = arcane::ui::TntWindow::create(
        tree, {}, {20, 30, 300, 180}, "Reusable window");
    const arcane::ui::widget_id button = arcane::ui::TntButton::create(
        tree, window, {20, 80, 120, 30}, "Apply", 0x1234U);
    passed &= expect(tree.components().size() == 3, "TntWindow must own its reusable title label");
    passed &= expect(tree.components()[1].parent == window, "window title label must be parent-owned");
    passed &= expect(tree.components()[2].id == button, "button must keep deterministic slot ordering");
    const arcane::ui::widget_id buff_slot = arcane::ui::TntBuffSlot::create(
        tree, window, {12, 120, 36, 36}, 5023U);
    const auto* buff_state = std::get_if<arcane::ui::icon_slot>(
        &tree.components()[buff_slot.slot - 1U].state);
    passed &= expect(
        buff_state != nullptr && buff_state->resource_id == 5023U &&
            buff_state->content_kind == arcane::ui::slot_content_kind::buff_card,
        "community reward must retain its native buff-card slot type");

    arcane::ui::wire::diff_batch batch{};
    batch.header.generation = tree.generation();
    batch.header.total_count = 1;
    batch.header.first_index = 0;
    batch.header.record_count = 1;
    batch.header.flags = arcane::ui::wire::batch_begin | arcane::ui::wire::batch_end;
    batch.records[0].id = {1, tree.generation()};
    batch.records[0].kind = arcane::ui::widget_kind::panel;
    batch.records[0].rectangle = {1, 2, 3, 4};
    batch.records[0].action_argument = 77;

    arcane::ipc::command_payload wire_command{};
    wire_command.type = arcane::ipc::command_type::apply_ui_diff;
    wire_command.feature = arcane::ipc::feature_id::community_quests;
    wire_command.data_size = static_cast<std::uint32_t>(arcane::ui::wire::encoded_size(1));
    std::memcpy(wire_command.data.data(), &batch, wire_command.data_size);
    arcane::ui::wire::diff_batch decoded{};
    passed &= expect(arcane::ui::wire::decode(wire_command, decoded), "valid UI batch must decode");
    passed &= expect(decoded.records[0].rectangle.width == 3, "UI batch must preserve bounds");
    passed &= expect(
        decoded.records[0].action_argument == 77,
        "UI batch must preserve the per-widget action argument");

    wire_command.data_size -= 1;
    passed &= expect(
        !arcane::ui::wire::decode(wire_command, decoded),
        "truncated UI batch must be rejected");

    arcane::host::feature_registry features;
    features.dispatch(packet_event("arc_spset 2 1 1 100002"));
    arcane::ipc::command_payload action_command{};
    passed &= expect(
        features.build_command(
            action_event(arcane::ipc::feature_id::specialist_build_sets, 0x0101U),
            action_command),
        "specialist set button must build an outbound packet");
    passed &= expect(
        command_text(action_command) == "arc_spset 1 100002",
        "specialist set packet must preserve the server transport id");
    passed &= expect(
        features.build_command(
            action_event(
                arcane::ipc::feature_id::specialist_build_sets,
                0x0102U,
                100777U),
            action_command),
        "specialist card action must accept its per-window transport id");
    passed &= expect(
        command_text(action_command) == "arc_spset 2 100777",
        "specialist packet must prefer the clicked card transport id");

    passed &= expect(
        features.build_command(
            action_event(arcane::ipc::feature_id::community_quests, 0xC001U),
            action_command),
        "opening community missions must request the server snapshot");
    passed &= expect(
        command_text(action_command) == "cqopen",
        "community mission request must preserve the server packet header");

    passed &= expect(
        features.build_command(
            action_event(arcane::ipc::feature_id::status_timers, 0xC002U),
            action_command),
        "opening event timers must request the server snapshot");
    passed &= expect(
        command_text(action_command) == "arc_timers",
        "event timer request must preserve the server packet header");

    std::string battle_pass_packet = "bpm 12 1 950 0 0";
    for (int index = 0; index < 12; ++index) {
        battle_pass_packet += " " + std::to_string(300 + index) +
            " 3 1 0 15 0 0 60 0 0 0 0";
    }
    features.dispatch(packet_event(battle_pass_packet));
    std::size_t battle_pass_override_count = 0;
    bool late_battle_pass_override = false;
    for (const arcane::ui::component& component :
         features.views().battle_pass().components()) {
        const auto* label_state = std::get_if<arcane::ui::label>(&component.state);
        if (label_state == nullptr ||
            (label_state->metadata &
             arcane::contracts::battle_pass::override_metadata_mask) !=
                arcane::contracts::battle_pass::override_metadata_tag) {
            continue;
        }
        ++battle_pass_override_count;
        late_battle_pass_override = late_battle_pass_override ||
            (label_state->metadata &
             arcane::contracts::battle_pass::override_select_id_mask) == 311U;
    }
    passed &= expect(
        battle_pass_override_count == 12 && late_battle_pass_override,
        "battle-pass transport must retain missions beyond the nine visible rows");
    passed &= expect(
        features.views().battle_pass().components().size() <= 128U,
        "complete battle-pass override catalog must remain within the UI wire limit");

    features.dispatch(packet_event("gest 1000000"));
    bool fortuna_title = false;
    bool fortuna_close = false;
    bool fortuna_cost = false;
    bool fortuna_reel_metadata = false;
    for (const arcane::ui::component& component :
         features.views().gold_eater().components()) {
        if (const auto* window_state = std::get_if<arcane::ui::window>(&component.state)) {
            fortuna_title = window_state->title == "Fortuna's Wheel";
        } else if (const auto* button_state = std::get_if<arcane::ui::graphic_button>(
                       &component.state)) {
            fortuna_close = fortuna_close || button_state->action == 0x0202U;
        } else if (const auto* label_state = std::get_if<arcane::ui::label>(&component.state)) {
            fortuna_cost = fortuna_cost ||
                label_state->text == "Cost : 1 000 000 gold";
        } else if (const auto* panel_state = std::get_if<arcane::ui::panel>(&component.state)) {
            fortuna_reel_metadata = fortuna_reel_metadata ||
                (panel_state->metadata & 0xFF000000U) == 0x47000000U;
        }
    }
    passed &= expect(fortuna_title, "Fortuna window must use its player-facing name");
    passed &= expect(fortuna_close, "Fortuna window must expose a native close action");
    passed &= expect(
        fortuna_cost,
        "Fortuna cost must use grouped digits and the gold unit");
    passed &= expect(
        fortuna_reel_metadata,
        "Fortuna reel must expose bounded animation state to the native renderer");
    passed &= expect(
        features.build_command(
            action_event(arcane::ipc::feature_id::gold_eater, 0x0201U),
            action_command),
        "Gold Eater ready state must accept the spin action");
    passed &= expect(command_text(action_command) == "gespin", "Gold Eater action must send gespin");
    features.dispatch(packet_event(
        "geres 1 1000000 3 100 1 0 200 2 1 300 3 2"));
    bool fortuna_slots_lowered = false;
    for (const arcane::ui::component& component :
         features.views().gold_eater().components()) {
        if (component.kind == arcane::ui::widget_kind::icon_slot &&
            component.rectangle.y == 25) {
            fortuna_slots_lowered = true;
            break;
        }
    }
    passed &= expect(
        fortuna_slots_lowered,
        "Fortuna reward icons must sit below the selector's top edge");
    passed &= expect(
        features.build_command(
            action_event(arcane::ipc::feature_id::gold_eater, 0x0203U),
            action_command),
        "Fortuna landing must accept the claim action while a result is pending");
    passed &= expect(
        command_text(action_command) == "geclaim",
        "Fortuna landing must send geclaim after the animation");
    features.dispatch(packet_event("gefin 1000000"));
    bool fortuna_reward_name_metadata = false;
    for (const arcane::ui::component& component :
         features.views().gold_eater().components()) {
        const auto* label_state = std::get_if<arcane::ui::label>(&component.state);
        fortuna_reward_name_metadata = fortuna_reward_name_metadata ||
            (label_state != nullptr &&
             (label_state->metadata & 0xFF000000U) == 0x48000000U);
    }
    passed &= expect(
        fortuna_reward_name_metadata,
        "Fortuna delivered state must identify the winning item for native localization");
    passed &= expect(
        features.build_command(
            action_event(arcane::ipc::feature_id::gold_eater, 0x0201U),
            action_command),
        "Fortuna delivered state must allow another spin");
    passed &= expect(
        command_text(action_command) == "gespin",
        "Fortuna re-spin must send gespin after the previous claim");

    arcane::state::wire::map_color_sample map_sample{};
    map_sample.flags = arcane::state::wire::map_has_fog |
        arcane::state::wire::map_has_object;
    map_sample.fog_rgb = 0x00112233U;
    map_sample.fog_intensity = {0.25F, 0.75F};
    map_sample.object_rgb = {1.0F, 0.5F, 0.25F};
    map_sample.object_rgb_delta = {0.1F, 0.2F, 0.3F};
    features.dispatch(state_event(arcane::ipc::feature_id::map_color, map_sample));
    passed &= expect(
        features.native_states().map_color().revision == 1 &&
            features.native_states().map_color().sample.fog_rgb == 0x00112233U,
        "native map snapshot must cross the bounded state event path");

    map_sample.fog_intensity[0] = std::numeric_limits<float>::quiet_NaN();
    features.dispatch(state_event(arcane::ipc::feature_id::map_color, map_sample));
    passed &= expect(
        features.native_states().map_color().revision == 1,
        "non-finite native map snapshots must be rejected");

    arcane::state::wire::connection_channel_sample channel_sample{};
    channel_sample.flags = arcane::state::wire::connection_has_channel;
    channel_sample.server = 4;
    channel_sample.channel = 2;
    features.dispatch(state_event(
        arcane::ipc::feature_id::connection_state,
        channel_sample));
    passed &= expect(
        features.native_states().connection_channel().sample.server == 4 &&
            features.native_states().connection_channel().sample.channel == 2,
        "server/channel snapshot must preserve decoded values");

    arcane::state::wire::player_character_sample player_sample{};
    player_sample.flags = arcane::state::wire::player_has_character;
    player_sample.character_id = 9876;
    features.dispatch(state_event(
        arcane::ipc::feature_id::character_customization,
        player_sample));
    passed &= expect(
        features.native_states().player_character().revision == 1 &&
            features.native_states().player_character().sample.character_id == 9876,
        "player identity must cross the bounded state event path");

    player_sample.flags = 0;
    features.dispatch(state_event(
        arcane::ipc::feature_id::character_customization,
        player_sample));
    passed &= expect(
        features.native_states().player_character().revision == 1,
        "inconsistent player identity flags must be rejected");

    if (!passed) {
        return 1;
    }
    std::cout << "FOCUSED_UI_WIRE_ACTIONS=PASS\n";
    return 0;
}
