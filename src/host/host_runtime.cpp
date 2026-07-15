#include "host_runtime.hpp"

#include <array>
#include <cstddef>

#include <arcane/contracts/client_contract.generated.hpp>

#include "ui_command_stream.hpp"
#include "snapshot_command_stream.hpp"

namespace arcane::host {
namespace {

bool expected_hash(std::array<std::byte, 32>& output) noexcept {
    constexpr std::string_view text = contracts::sha256_hex;
    auto nibble = [](char value) noexcept -> int {
        if (value >= '0' && value <= '9') return value - '0';
        if (value >= 'A' && value <= 'F') return value - 'A' + 10;
        if (value >= 'a' && value <= 'f') return value - 'a' + 10;
        return -1;
    };
    if (text.size() != output.size() * 2) {
        return false;
    }
    for (std::size_t index = 0; index < output.size(); ++index) {
        const int high = nibble(text[index * 2]);
        const int low = nibble(text[index * 2 + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        output[index] = static_cast<std::byte>((high << 4) | low);
    }
    return true;
}

} // namespace

DWORD host_runtime::run() noexcept {
    game_process_.reset(::OpenProcess(
        SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
        FALSE,
        options_.game_pid));
    if (!game_process_) {
        return ::GetLastError();
    }
    if (!accept_and_authenticate()) {
        return ERROR_ACCESS_DENIED;
    }
    if (!publish_feature_configuration()) {
        return ERROR_WRITE_FAULT;
    }
    const feature_status* discord_status = features_.find(ipc::feature_id::discord_presence);
    if (discord_status != nullptr && discord_status->enabled && discord_application_id_ != 0) {
        const bool connected = discord_presence_.start(
            discord_application_id_, options_.game_pid);
        (void)connected;
    }

    while (game_is_alive()) {
        ipc::received_frame frame{};
        const ipc::io_result result = pipe_.receive(frame);
        if (result == ipc::io_result::closed) {
            break;
        }
        if (result != ipc::io_result::success || frame.header.sequence <= last_sequence_) {
            return ERROR_INVALID_DATA;
        }
        last_sequence_ = frame.header.sequence;

        if (frame.header.type == ipc::message_type::shutdown) {
            break;
        }
        if (frame.header.type == ipc::message_type::heartbeat) {
            if (!ipc::decode_payload(frame, dropped_agent_events_)) {
                return ERROR_INVALID_DATA;
            }
            features_.tick();
            if (!publish_updated_views()) {
                return ERROR_WRITE_FAULT;
            }
            continue;
        }
        if (frame.header.type != ipc::message_type::event) {
            return ERROR_INVALID_DATA;
        }

        ipc::event_payload event{};
        if (!ipc::decode_payload(frame, event) || event.data_size > event.data.size()) {
            return ERROR_INVALID_DATA;
        }
        features_.dispatch(event);
        ipc::command_payload action_command{};
        if (features_.build_command(event, action_command) &&
            pipe_.send(
                ipc::message_type::command,
                outgoing_sequence_++,
                action_command) != ipc::io_result::success) {
            return ERROR_WRITE_FAULT;
        }
        if (!publish_updated_snapshots()) {
            return ERROR_WRITE_FAULT;
        }
        if (!publish_updated_views()) {
            return ERROR_WRITE_FAULT;
        }
    }

    features_.shutdown();
    discord_presence_.stop();
    return ERROR_SUCCESS;
}

bool host_runtime::publish_updated_snapshots() noexcept {
    const server_packet_features& state = features_.packet_features();

    const feature_status* target_status = features_.find(ipc::feature_id::space_target_block);
    if (target_status != nullptr && target_status->enabled &&
        target_block_revision_ != state.target_block_revision()) {
        if (!send_target_block_snapshot(
                pipe_, outgoing_sequence_, state.target_block_revision(), state.target_blocks())) {
            return false;
        }
        target_block_revision_ = state.target_block_revision();
    }

    const feature_status* guard_status = features_.find(ipc::feature_id::guard_talk);
    if (guard_status != nullptr && guard_status->enabled &&
        guard_talk_revision_ != state.talkable_guard_revision()) {
        if (!send_guard_talk_snapshot(
                pipe_, outgoing_sequence_, state.talkable_guard_revision(), state.talkable_guards())) {
            return false;
        }
        guard_talk_revision_ = state.talkable_guard_revision();
    }

    const feature_status* rank_status = features_.find(ipc::feature_id::role_rank_icons);
    if (rank_status != nullptr && rank_status->enabled &&
        rank_icon_revision_ != state.rank_icon_revision()) {
        if (!send_rank_icon_snapshot(
                pipe_, outgoing_sequence_, state.rank_icon_revision(), state.rank_icons())) {
            return false;
        }
        rank_icon_revision_ = state.rank_icon_revision();
    }
    return true;
}

bool host_runtime::publish_feature_configuration() noexcept {
    const std::size_t count = static_cast<std::size_t>(ipc::feature_id::count);
    for (std::size_t value = 1; value < count; ++value) {
        const ipc::feature_id feature = static_cast<ipc::feature_id>(value);
        const feature_status* status = features_.find(feature);
        if (status == nullptr) {
            return false;
        }
        ipc::command_payload command{};
        command.type = ipc::command_type::set_feature_enabled;
        command.feature = feature;
        command.data_size = 1;
        command.data[0] = status->enabled ? std::byte{1} : std::byte{0};
        if (pipe_.send(
                ipc::message_type::command,
                outgoing_sequence_++,
                command) != ipc::io_result::success) {
            return false;
        }
    }
    return true;
}

bool host_runtime::accept_and_authenticate() noexcept {
    if (!pipe_.create_and_accept(options_.pipe_name, options_.game_pid)) {
        return false;
    }

    ipc::received_frame frame{};
    if (pipe_.receive(frame) != ipc::io_result::success ||
        frame.header.type != ipc::message_type::handshake) {
        return false;
    }
    last_sequence_ = frame.header.sequence;

    ipc::handshake_payload handshake{};
    const bool accepted = ipc::decode_payload(frame, handshake) && validate_handshake(handshake);
    const std::uint32_t result = accepted ? 1U : 0U;
    if (pipe_.send(ipc::message_type::handshake_result, 1, result) != ipc::io_result::success) {
        return false;
    }
    return accepted;
}

bool host_runtime::validate_handshake(const ipc::handshake_payload& handshake) const noexcept {
    std::array<std::byte, 32> hash{};
    return expected_hash(hash) &&
        handshake.nonce == options_.nonce &&
        handshake.client_sha256 == hash &&
        handshake.game_pid == options_.game_pid &&
        handshake.host_pid == ::GetCurrentProcessId() &&
        handshake.agent_build == 1;
}

bool host_runtime::game_is_alive() const noexcept {
    return game_process_ && ::WaitForSingleObject(game_process_.get(), 0) == WAIT_TIMEOUT;
}

bool host_runtime::publish_updated_views() noexcept {
    struct view_binding final {
        ipc::feature_id feature;
        const ui::tree* tree;
    };
    const feature_views& views = features_.views();
    const std::array<view_binding, 9> bindings{{
        {ipc::feature_id::community_quests, &views.community_quests()},
        {ipc::feature_id::status_timers, &views.status_timers()},
        {ipc::feature_id::specialist_build_sets, &views.specialist_build_sets()},
        {ipc::feature_id::gold_eater, &views.gold_eater()},
        {ipc::feature_id::map_boss, &views.map_boss()},
        {ipc::feature_id::raid_box_drop, &views.raid_box_drop()},
        {ipc::feature_id::ftpt_gauge, &views.ftpt()},
        {ipc::feature_id::battle_pass, &views.battle_pass()},
        {ipc::feature_id::raid_list, &views.raid_list()},
    }};

    for (const view_binding& binding : bindings) {
        const std::size_t index = static_cast<std::size_t>(binding.feature);
        if (index >= ui_generations_.size() || binding.tree == nullptr) {
            return false;
        }
        const feature_status* status = features_.find(binding.feature);
        if (status == nullptr || !status->enabled) {
            continue;
        }
        if (ui_generations_[index] == binding.tree->generation()) {
            continue;
        }
        if (!send_ui_tree(pipe_, outgoing_sequence_, binding.feature, *binding.tree)) {
            return false;
        }
        ui_generations_[index] = binding.tree->generation();
    }
    return true;
}

} // namespace arcane::host
