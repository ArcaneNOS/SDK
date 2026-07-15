#include "feature_registry.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstring>
#include <string_view>
#include <utility>

namespace arcane::host {
namespace {

constexpr std::array<std::string_view, feature_registry::feature_count> names{
    "character_customization", "connection_state", "map_color", "game_file_catalog",
    "battle_pass", "community_quests", "packet_bridge", "raid_list", "raid_box_drop",
    "standard_info", "character_creation", "upgrade_timing", "upgrade_booster",
    "item_buff_slots", "ftpt_gauge", "companion_skill_bar", "ancelloan_skill_bar",
    "minimap_layout", "specialist_build_sets", "status_timers", "map_boss", "gold_eater",
    "title_favorite", "role_name_color", "role_rank_icons", "reputation_icons",
    "wing_override", "dragon_fairy", "motion_emotes", "space_target_block", "guard_talk",
    "quickslot_mount", "sp_perfection_limited", "crafting_sp_card", "family_reward_fxp",
    "transport_crypto", "login_authorization", "stock_safety_guards", "discord_presence",
    "rarity_text", "resolution_options", "armor_weapon_glow", "fps_timing",
    "postbox_bulk_delete", "inventory_search",
};

// A configuration toggle can only enable a slice whose current V2 ownership path
// exists. Model-only slices remain available for packet-state migration, while an
// unresolved native patch point remains unavailable and therefore inert.
constexpr std::array<bool, feature_registry::feature_count> available{
    true,  // character_customization (bounded player identity + role catalog model)
    true,  // connection_state
    true,  // map_color (guarded native telemetry snapshot)
    false, // game_file_catalog
    true,  // battle_pass
    true,  // community_quests
    true,  // packet_bridge
    true,  // raid_list
    true,  // raid_box_drop
    true,  // standard_info (exact manager contract + reversible UI-thread reconciliation)
    true,  // character_creation (corrected unique windows + reversible nine-site transaction)
    true,  // upgrade_timing (reversible exact 23-site duration transaction)
    true,  // upgrade_booster (embedded TNT selector + one-shot exact up_gr rewrite)
    true,  // item_buff_slots (reversible exact parser + fourteen-render-site transaction)
    true,  // ftpt_gauge
    true,  // companion_skill_bar (packet-state atomics + guarded UI-thread merge)
    true,  // ancelloan_skill_bar (bounded guarded stock-widget tree reconciliation)
    true,  // minimap_layout (exact stock refresh call + guarded bounds sync)
    true,  // specialist_build_sets
    true,  // status_timers
    true,  // map_boss
    true,  // gold_eater
    true,  // title_favorite (verified stock owner chain + bounded UI-thread ordering/controls)
    true,  // role_name_color (exact draw-frame hook + fixed catalog)
    true,  // role_rank_icons (atomic snapshot + native renderer hook)
    true,  // reputation_icons (shared exact renderer path with role_rank_icons)
    true,  // wing_override (exact pre-resolve jump-table hook; embedded additional family)
    true,  // dragon_fairy (exact setup/render hooks, archive-gated in the agent)
    true,  // motion_emotes (bounded configured UI-thread hotkey dispatcher)
    true,  // space_target_block (atomic snapshot + native filter hook)
    true,  // guard_talk (atomic snapshot + native request hook)
    true,  // quickslot_mount
    true,  // sp_perfection_limited (transactional exact card/stone hooks)
    true,  // crafting_sp_card (reversible exact JAE-to-JA branch patch)
    true,  // family_reward_fxp
    true,  // transport_crypto (transactional Winsock callsites + server-compatible CNG AEAD)
    true,  // login_authorization
    false, // stock_safety_guards
    true,  // discord_presence (bounded direct Discord desktop IPC; disabled by default)
    false, // rarity_text
    false, // resolution_options
    false, // armor_weapon_glow
    true,  // fps_timing (verified aligned global, atomic reversible stock-value patch)
    true,  // postbox_bulk_delete (verified stock page/list chain + acknowledged pcl 5 queue)
    true,  // inventory_search (verified stock form/slot tree + localized item lookup)
};

struct native_action_payload final {
    std::uint32_t action;
    std::uint32_t argument;
};

[[nodiscard]] bool append(
    std::array<char, 128>& buffer,
    std::size_t& size,
    std::string_view value) noexcept {
    if (value.size() > buffer.size() - size) {
        return false;
    }
    std::memcpy(buffer.data() + size, value.data(), value.size());
    size += value.size();
    return true;
}

template <typename Integer>
[[nodiscard]] bool append_integer(
    std::array<char, 128>& buffer,
    std::size_t& size,
    Integer value) noexcept {
    const auto result = std::to_chars(buffer.data() + size, buffer.data() + buffer.size(), value);
    if (result.ec != std::errc{}) {
        return false;
    }
    size = static_cast<std::size_t>(result.ptr - buffer.data());
    return true;
}

} // namespace

feature_registry::feature_registry(const host_configuration& configuration) noexcept {
    for (std::size_t index = 0; index < features_.size(); ++index) {
        const ipc::feature_id id = static_cast<ipc::feature_id>(index + 1);
        features_[index] = feature_status{
            id, names[index], available[index], available[index] && configuration.enabled(id), 0};
    }
}

void feature_registry::dispatch(const ipc::event_payload& event) noexcept {
    ipc::feature_id owner = event.feature;
    if (event.type == ipc::event_type::lifecycle &&
        event.data_size == sizeof(ipc::lifecycle_event)) {
        ipc::lifecycle_event lifecycle{};
        std::memcpy(&lifecycle, event.data.data(), sizeof(lifecycle));
        if (lifecycle == ipc::lifecycle_event::connection_closed) {
            packet_features_.on_connection_closed();
            native_states_.clear();
            views_.clear();
        }
    }
    feature_status* owner_status = find_mutable(owner);
    if (event.type == ipc::event_type::state_sample &&
        owner_status != nullptr && owner_status->enabled) {
        const bool applied = native_states_.dispatch(event);
        (void)applied;
    }
    if ((event.type == ipc::event_type::packet_sent ||
         event.type == ipc::event_type::packet_received) &&
        event.data_size <= event.data.size()) {
        const auto* text = reinterpret_cast<const char*>(event.data.data());
        owner = packets_.route(std::string_view(text, event.data_size));
        if (event.type == ipc::event_type::packet_received) {
            packet_features_.dispatch(std::string_view(text, event.data_size));
            views_.refresh(packet_features_);
        } else {
            packet_features_.dispatch_sent(std::string_view(text, event.data_size));
        }
    }

    if (feature_status* feature = find_mutable(owner); feature != nullptr && feature->enabled) {
        ++feature->event_count;
    }
}

void feature_registry::tick() noexcept {
    views_.refresh(packet_features_);
}

bool feature_registry::build_command(
    const ipc::event_payload& event,
    ipc::command_payload& command) const noexcept {
    if (event.type != ipc::event_type::native_action ||
        event.data_size != sizeof(native_action_payload)) {
        return false;
    }
    native_action_payload action{};
    std::memcpy(&action, event.data.data(), sizeof(action));
    const feature_status* status = find(event.feature);
    if (status == nullptr || !status->enabled) {
        return false;
    }

    std::array<char, 128> packet{};
    std::size_t size = 0;
    if (event.feature == ipc::feature_id::specialist_build_sets &&
        (action.action == 0x0101U || action.action == 0x0102U)) {
        const specialist_build_set_state& state = packet_features_.specialist_build_sets();
        const std::uint64_t transport_id = action.argument != 0
            ? action.argument
            : state.transport_id;
        if (transport_id == 0 ||
            !append(packet, size, "arc_spset ") ||
            !append_integer(packet, size, action.action == 0x0102U ? 2U : 1U) ||
            !append(packet, size, " ") ||
            !append_integer(packet, size, transport_id)) {
            return false;
        }
    } else if (event.feature == ipc::feature_id::community_quests &&
               action.action == 0xC001U) {
        if (!append(packet, size, "cqopen")) {
            return false;
        }
    } else if (event.feature == ipc::feature_id::status_timers &&
               action.action == 0xC002U) {
        if (!append(packet, size, "arc_timers")) {
            return false;
        }
    } else if (event.feature == ipc::feature_id::gold_eater &&
               action.action == 0x0201U) {
        const gold_eater_state& state = packet_features_.gold_eater();
        if (!state.active ||
            (state.phase != gold_eater_phase::ready &&
             state.phase != gold_eater_phase::delivered) ||
            !append(packet, size, "gespin")) {
            return false;
        }
    } else if (event.feature == ipc::feature_id::gold_eater &&
               action.action == 0x0203U) {
        const gold_eater_state& state = packet_features_.gold_eater();
        if (!state.active || state.phase != gold_eater_phase::spinning ||
            !append(packet, size, "geclaim")) {
            return false;
        }
    } else {
        return false;
    }

    command = {};
    command.type = ipc::command_type::send_packet;
    command.feature = event.feature;
    command.data_size = static_cast<std::uint32_t>(size);
    std::memcpy(command.data.data(), packet.data(), size);
    return true;
}

void feature_registry::shutdown() noexcept {
    packet_features_.clear_world_state();
    native_states_.clear();
    views_.clear();
    for (feature_status& feature : features_) {
        feature.enabled = false;
    }
}

const feature_status* feature_registry::find(ipc::feature_id id) const noexcept {
    const std::size_t index = static_cast<std::size_t>(id);
    if (index == 0 || index > features_.size()) {
        return nullptr;
    }
    return &features_[index - 1];
}

feature_status* feature_registry::find_mutable(ipc::feature_id id) noexcept {
    return const_cast<feature_status*>(std::as_const(*this).find(id));
}

} // namespace arcane::host
