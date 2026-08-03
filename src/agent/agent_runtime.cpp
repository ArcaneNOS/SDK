#include "agent_runtime.hpp"

#include <array>
#include <cstring>
#include <span>

#include <arcane/diagnostics/crash_diagnostics.hpp>

#include "client_verifier.hpp"
#include "battle_pass_override.hpp"
#include "client_lifetime_pipe.hpp"
#include "client_packet_sender.hpp"
#include "companion_skill_bar.hpp"
#include "connection_close_hook.hpp"
#include "dragon_fairy_hooks.hpp"
#include "family_reward_hook.hpp"
#include "feature_gate.hpp"
#include "host_process.hpp"
#include "inventory_search.hpp"
#include "crafting_window_persistence.hpp"
#include "raid_map_transition_screen.hpp"
#include "keybind_suppression.hpp"
#include "raid_loading_skip.hpp"
#include "login_authorization_hook.hpp"
#include "minimap_layout_hook.hpp"
#include "motion_emotes.hpp"
#include "native_ui_renderer.hpp"
#include "packet_bridge_hook.hpp"
#include "pipe_client.hpp"
#include "postbox_bulk_delete.hpp"
#include "quickslot_mount_hooks.hpp"
#include "rank_icon_hooks.hpp"
#include "role_name_hook.hpp"
#include "sp_perfection_hooks.hpp"
#include "specialist_build_selector.hpp"
#include "state_snapshot.hpp"
#include "standard_info.hpp"
#include "static_feature_patches.hpp"
#include "startup_diagnostics.hpp"
#include "target_interaction_hooks.hpp"
#include "title_favorite.hpp"
#include "transport/transport_runtime.hpp"
#include "ui_thread_dispatcher.hpp"
#include "upgrade_booster.hpp"
#include "wing_override_hook.hpp"

namespace arcane::agent {
namespace {

agent_runtime global_runtime;

struct command_reader_context final {
    agent_runtime* runtime = nullptr;
    pipe_client* channel = nullptr;
    HANDLE stop_event = nullptr;
    volatile LONG* status = nullptr;
};

constexpr LONG command_reader_running = 0;
constexpr LONG command_reader_stopped = 1;
constexpr LONG command_reader_failed = 2;

void record_optional_hook(
    const char* stage,
    bool installed,
    std::span<const ipc::feature_id> features) noexcept {
    record_startup_stage(stage, installed, installed ? ERROR_SUCCESS : ERROR_INVALID_DATA);
    if (installed) {
        return;
    }
    for (const ipc::feature_id feature : features) {
        const bool blocked = block_feature(feature);
        (void)blocked;
    }
}

} // namespace

agent_runtime& runtime() noexcept {
    return global_runtime;
}

runtime_state agent_runtime::state() const noexcept {
    const LONG value = ::InterlockedCompareExchange(
        const_cast<volatile LONG*>(&state_), 0, 0);
    return static_cast<runtime_state>(value);
}

void agent_runtime::set_state(runtime_state value) noexcept {
    ::InterlockedExchange(&state_, static_cast<LONG>(value));
}

bool agent_runtime::start(HMODULE module) noexcept {
    const runtime_state current = state();
    if (current == runtime_state::starting || current == runtime_state::active) {
        return true;
    }
    if (current == runtime_state::stopping) {
        return false;
    }
    if (thread_) {
        const DWORD worker_state = ::WaitForSingleObject(thread_.get(), 0);
        if (worker_state == WAIT_TIMEOUT || worker_state == WAIT_FAILED) {
            return false;
        }
        thread_.reset();
        stop_event_.reset();
    }
    if (::InterlockedCompareExchange(
            &state_,
            static_cast<LONG>(runtime_state::starting),
            static_cast<LONG>(current)) != static_cast<LONG>(current)) {
        return state() == runtime_state::active;
    }

    module_ = module;
    stop_event_.reset(::CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!stop_event_) {
        set_state(runtime_state::degraded);
        return false;
    }

    thread_.reset(::CreateThread(nullptr, 0, thread_entry, this, 0, nullptr));
    if (!thread_) {
        stop_event_.reset();
        set_state(runtime_state::degraded);
        return false;
    }
    return true;
}

void agent_runtime::stop() noexcept {
    const runtime_state current = state();
    if (current == runtime_state::dormant || current == runtime_state::stopped) {
        return;
    }
    set_state(runtime_state::stopping);
    if (stop_event_) {
        ::SetEvent(stop_event_.get());
    }
    if (thread_) {
        (void)::CancelSynchronousIo(thread_.get());
        const DWORD worker_state = ::WaitForSingleObject(thread_.get(), 5'000);
        if (worker_state != WAIT_OBJECT_0) {
            set_state(runtime_state::degraded);
            return;
        }
        thread_.reset();
    }
    stop_event_.reset();
    set_state(runtime_state::stopped);
}

bool agent_runtime::emit_packet(bool sent, const char* data, std::size_t size) noexcept {
    if (state() != runtime_state::active || data == nullptr || size == 0 ||
        size > ipc::max_payload_size) {
        return false;
    }
    ipc::event_payload event{};
    event.type = sent ? ipc::event_type::packet_sent : ipc::event_type::packet_received;
    event.feature = ipc::feature_id::packet_bridge;
    event.data_size = static_cast<std::uint32_t>(size);
    std::memcpy(event.data.data(), data, size);
    return events_.try_push(event);
}

bool agent_runtime::emit_native_action(
    ipc::feature_id feature,
    std::uint32_t action,
    std::uint32_t argument) noexcept {
    if (state() != runtime_state::active ||
        feature <= ipc::feature_id{} || feature >= ipc::feature_id::count || action == 0) {
        return false;
    }
    struct action_payload final {
        std::uint32_t action;
        std::uint32_t argument;
    };
    const action_payload data{action, argument};
    ipc::event_payload event{};
    event.type = ipc::event_type::native_action;
    event.feature = feature;
    event.data_size = sizeof(data);
    std::memcpy(event.data.data(), &data, sizeof(data));
    return events_.try_push(event);
}

bool agent_runtime::emit_lifecycle(ipc::lifecycle_event value) noexcept {
    if (state() != runtime_state::active || value <= ipc::lifecycle_event{}) {
        return false;
    }
    ipc::event_payload event{};
    event.type = ipc::event_type::lifecycle;
    event.feature = ipc::feature_id::connection_state;
    event.data_size = sizeof(value);
    std::memcpy(event.data.data(), &value, sizeof(value));
    return events_.try_push(event);
}

bool agent_runtime::emit_state_sample(
    ipc::feature_id feature,
    const void* data,
    std::size_t size) noexcept {
    if (state() != runtime_state::active ||
        feature <= ipc::feature_id{} || feature >= ipc::feature_id::count ||
        data == nullptr || size == 0 || size > ipc::max_payload_size) {
        return false;
    }
    ipc::event_payload event{};
    event.type = ipc::event_type::state_sample;
    event.feature = feature;
    event.data_size = static_cast<std::uint32_t>(size);
    std::memcpy(event.data.data(), data, size);
    return events_.try_push(event);
}

bool agent_runtime::queue_packet(const char* data, std::size_t size) noexcept {
    if (state() != runtime_state::active || data == nullptr || size == 0 ||
        size > ipc::max_payload_size || std::memchr(data, '\0', size) != nullptr) {
        return false;
    }
    packet_work_item item{};
    item.size = static_cast<std::uint32_t>(size);
    std::memcpy(item.bytes.data(), data, size);
    if (!packet_commands_.try_push(item)) {
        return false;
    }
    wake_ui_thread_dispatcher();
    return true;
}

DWORD WINAPI agent_runtime::thread_entry(void* context) noexcept {
    diagnostics::prepare_crash_reporting_for_current_thread();
    return static_cast<agent_runtime*>(context)->run();
}

DWORD WINAPI agent_runtime::command_thread_entry(void* opaque) noexcept {
    diagnostics::prepare_crash_reporting_for_current_thread();
    auto* context = static_cast<command_reader_context*>(opaque);
    if (context == nullptr || context->runtime == nullptr || context->channel == nullptr ||
        context->stop_event == nullptr || context->status == nullptr) {
        return ERROR_INVALID_PARAMETER;
    }

    while (::WaitForSingleObject(context->stop_event, 0) == WAIT_TIMEOUT) {
        ipc::command_payload command{};
        const pipe_client::command_read_result result =
            context->channel->read_command(command);
        if (result == pipe_client::command_read_result::command) {
            context->runtime->apply_command(command);
            continue;
        }

        const bool stopping =
            ::WaitForSingleObject(context->stop_event, 0) == WAIT_OBJECT_0;
        ::InterlockedExchange(
            context->status,
            stopping ? command_reader_stopped : command_reader_failed);
        return result == pipe_client::command_read_result::shutdown
            ? ERROR_SUCCESS
            : ERROR_PIPE_NOT_CONNECTED;
    }

    ::InterlockedExchange(context->status, command_reader_stopped);
    return ERROR_SUCCESS;
}

DWORD agent_runtime::run() noexcept {
    initialize_startup_diagnostics(module_);
    record_startup_stage("agent.begin", true, ERROR_SUCCESS);
    const client_lifetime_pipe_result lifetime_pipe =
        connect_client_lifetime_pipe(stop_event_.get());
    if (lifetime_pipe.status != client_lifetime_pipe_status::not_configured) {
        const bool connected = lifetime_pipe.status == client_lifetime_pipe_status::connected ||
            lifetime_pipe.status == client_lifetime_pipe_status::already_connected;
        record_startup_stage("launcher-lifetime-pipe", connected, lifetime_pipe.error);
    }
    reset_feature_gates();
    reset_state_snapshots();
    reset_companion_skill_bar();
    reset_battle_pass_overrides();
    reset_standard_info();
    reset_title_favorite();
    reset_upgrade_booster();
    reset_postbox_bulk_delete();
    reset_inventory_search();
    reset_raid_loading_skip();
    native_state_sampler_.reset();
    const client_verification client = verify_current_client();
    if (!client.valid) {
        record_startup_stage("client.verify", false, client.error);
        set_state(runtime_state::degraded);
        return client.error;
    }
    record_startup_stage("client.verify", true, ERROR_SUCCESS);

    if (!install_login_authorization_hook()) {
        record_startup_stage("hook.login-authorization", false, ERROR_INVALID_DATA);
        set_state(runtime_state::degraded);
        return ERROR_INVALID_DATA;
    }
    record_startup_stage("hook.login-authorization", true, ERROR_SUCCESS);

    host_session session{};
    if (!launch_host(module_, session)) {
        const DWORD error = ::GetLastError();
        record_startup_stage(
            "host.launch", false, error != ERROR_SUCCESS ? error : ERROR_PROCESS_ABORTED);
        set_state(runtime_state::degraded);
        return ERROR_PROCESS_ABORTED;
    }
    record_startup_stage("host.launch", true, ERROR_SUCCESS);

    pipe_client channel;
    if (!channel.connect(session, client.sha256, stop_event_.get())) {
        const DWORD error = ::GetLastError();
        record_startup_stage(
            "host.handshake", false,
            error != ERROR_SUCCESS ? error : ERROR_PIPE_NOT_CONNECTED);
        set_state(runtime_state::degraded);
        return ERROR_PIPE_NOT_CONNECTED;
    }
    record_startup_stage("host.handshake", true, ERROR_SUCCESS);

    if (!install_ui_thread_dispatcher(module_)) {
        record_startup_stage("hook.ui-dispatcher", false, ERROR_INVALID_THREAD_ID);
        set_state(runtime_state::degraded);
        return ERROR_INVALID_THREAD_ID;
    }
    record_startup_stage("hook.ui-dispatcher", true, ERROR_SUCCESS);

    if (!install_packet_bridge_hooks()) {
        record_startup_stage("hook.packet-bridge", false, ERROR_INVALID_DATA);
        uninstall_ui_thread_dispatcher();
        set_state(runtime_state::degraded);
        return ERROR_INVALID_DATA;
    }
    record_startup_stage("hook.packet-bridge", true, ERROR_SUCCESS);
    if (!transport::install_transport_crypto_hooks()) {
        record_startup_stage("hook.transport-crypto", false, ERROR_INVALID_DATA);
        uninstall_ui_thread_dispatcher();
        set_state(runtime_state::degraded);
        return ERROR_INVALID_DATA;
    }
    record_startup_stage("hook.transport-crypto", true, ERROR_SUCCESS);

    const std::array motion_features{ipc::feature_id::motion_emotes};
    record_optional_hook(
        "feature.motion-emotes", initialize_motion_emotes(module_), motion_features);
    const std::array title_features{ipc::feature_id::title_favorite};
    record_optional_hook(
        "feature.title-favorite", install_title_favorite_hooks(), title_features);
    const std::array battle_pass_features{ipc::feature_id::battle_pass};
    record_optional_hook(
        "feature.battle-pass", install_battle_pass_override_hook(), battle_pass_features);
    const std::array target_features{
        ipc::feature_id::space_target_block, ipc::feature_id::guard_talk};
    record_optional_hook(
        "feature.target-interaction", install_target_interaction_hooks(), target_features);
    const std::array rank_features{
        ipc::feature_id::role_rank_icons, ipc::feature_id::reputation_icons};
    record_optional_hook("feature.rank-icons", install_rank_icon_hooks(), rank_features);
    const std::array role_features{ipc::feature_id::role_name_color};
    record_optional_hook("feature.role-name", install_role_name_hook(), role_features);
    const std::array family_features{ipc::feature_id::family_reward_fxp};
    record_optional_hook(
        "feature.family-reward", install_family_reward_hook(), family_features);
    const std::array quickslot_features{ipc::feature_id::quickslot_mount};
    record_optional_hook(
        "feature.quickslot-mount", install_quickslot_mount_hooks(), quickslot_features);
    const std::array sp_features{ipc::feature_id::sp_perfection_limited};
    record_optional_hook("feature.sp-perfection", install_sp_perfection_hooks(), sp_features);
    record_optional_hook("feature.connection-close", install_connection_close_hook(), {});
    record_optional_hook(
        "feature.keybind-suppression", install_keybind_suppression_hook(), {});
    record_optional_hook(
        "feature.crafting-window-persistence", install_crafting_window_persistence(), {});
    record_optional_hook(
        "feature.raid-map-transition-screen", install_raid_map_transition_screen_patch(), {});
    record_optional_hook(
        "feature.raid-loading-skip", install_raid_loading_skip_hook(), {});
    const std::array minimap_features{ipc::feature_id::minimap_layout};
    record_optional_hook(
        "feature.minimap-layout", install_minimap_layout_hook(), minimap_features);
    const std::array specialist_features{ipc::feature_id::specialist_build_sets};
    record_optional_hook(
        "feature.specialist-selector", install_specialist_build_selector_hook(),
        specialist_features);
    const std::array wing_features{ipc::feature_id::wing_override};
    record_optional_hook("feature.wing-override", install_wing_override_hook(), wing_features);
    const std::array fairy_features{ipc::feature_id::dragon_fairy};
    record_optional_hook("feature.dragon-fairy", install_dragon_fairy_hooks(), fairy_features);
    const std::array booster_features{ipc::feature_id::upgrade_booster};
    record_optional_hook(
        "feature.upgrade-booster", install_upgrade_booster_hook(), booster_features);
    const std::array postbox_features{ipc::feature_id::postbox_bulk_delete};
    record_optional_hook(
        "feature.postbox-bulk-delete", initialize_postbox_bulk_delete(), postbox_features);
    const std::array inventory_search_features{ipc::feature_id::inventory_search};
    record_optional_hook(
        "feature.inventory-search", initialize_inventory_search(), inventory_search_features);

    set_state(runtime_state::active);
    record_startup_stage("agent.active", true, ERROR_SUCCESS);
    volatile LONG command_reader_status = command_reader_running;
    command_reader_context command_context{
        this,
        &channel,
        stop_event_.get(),
        &command_reader_status,
    };
    memory::unique_handle command_thread{
        ::CreateThread(nullptr, 0, command_thread_entry, &command_context, 0, nullptr)};
    if (!command_thread) {
        record_startup_stage("command-reader.create", false, ::GetLastError());
        set_state(runtime_state::degraded);
    }

    ULONGLONG next_heartbeat = ::GetTickCount64() + 1'000;
    ULONGLONG next_native_sample = ::GetTickCount64() + 100;
    while (command_thread &&
           ::WaitForSingleObject(stop_event_.get(), 10) == WAIT_TIMEOUT) {
        if (::WaitForSingleObject(session.process.get(), 0) == WAIT_OBJECT_0) {
            record_startup_stage("host.runtime", false, ERROR_PROCESS_ABORTED);
            set_state(runtime_state::degraded);
            break;
        }
        if (::InterlockedCompareExchange(
                &command_reader_status,
                command_reader_running,
                command_reader_running) != command_reader_running) {
            record_startup_stage("command-reader.runtime", false, ERROR_PIPE_NOT_CONNECTED);
            set_state(runtime_state::degraded);
            break;
        }

        ipc::event_payload event{};
        for (std::size_t count = 0; count < 64 && events_.try_pop(event); ++count) {
            if (event.type == ipc::event_type::lifecycle &&
                event.data_size == sizeof(ipc::lifecycle_event)) {
                ipc::lifecycle_event lifecycle{};
                std::memcpy(&lifecycle, event.data.data(), sizeof(lifecycle));
                if (lifecycle == ipc::lifecycle_event::connection_closed) {
                    native_state_sampler_.reset();
                }
            }
            if (!channel.send_event(event)) {
                record_startup_stage("event.write", false, ERROR_PIPE_NOT_CONNECTED);
                set_state(runtime_state::degraded);
                break;
            }
        }
        if (state() == runtime_state::degraded) {
            break;
        }

        const ULONGLONG now = ::GetTickCount64();
        if (now >= next_native_sample) {
            native_state_sampler_.sample(*this);
            next_native_sample = now + 500;
        }
        if (now >= next_heartbeat) {
            if (!channel.send_heartbeat(events_.dropped())) {
                record_startup_stage("heartbeat.write", false, ERROR_PIPE_NOT_CONNECTED);
                set_state(runtime_state::degraded);
                break;
            }
            next_heartbeat = now + 1'000;
        }
    }

    channel.cancel_pending_io();
    if (command_thread) {
        (void)::CancelSynchronousIo(command_thread.get());
        (void)::WaitForSingleObject(command_thread.get(), INFINITE);
    }
    channel.close();
    reset_static_feature_patches();
    reset_feature_gates();
    reset_state_snapshots();
    native_state_sampler_.reset();
    uninstall_ui_thread_dispatcher();
    reset_companion_skill_bar();
    reset_battle_pass_overrides();
    reset_standard_info();
    reset_title_favorite();
    reset_upgrade_booster();
    reset_postbox_bulk_delete();
    reset_inventory_search();
    reset_raid_loading_skip();
    ui_renderer().reset();
    if (state() == runtime_state::stopping) {
        set_state(runtime_state::stopped);
    }
    return ERROR_SUCCESS;
}

void agent_runtime::apply_command(const ipc::command_payload& command) noexcept {
    if (command.data_size > command.data.size()) {
        return;
    }
    if (command.type == ipc::command_type::set_feature_enabled) {
        if (command.data_size != 1) {
            return;
        }
        const std::uint8_t value = std::to_integer<std::uint8_t>(command.data[0]);
        if (value > 1) {
            return;
        }
        const bool enabled = value != 0;
        if (!update_static_feature_patch(command.feature, enabled)) {
            (void)set_feature_enabled(command.feature, false);
            return;
        }
        const bool updated = set_feature_enabled(command.feature, enabled);
        (void)updated;
        // Native layout features need a UI-thread pass immediately so hidden
        // stock forms are ready before their first draw.
        wake_ui_thread_dispatcher();
        return;
    }
    if (command.type == ipc::command_type::send_packet) {
        if (command.data_size == 0 || command.data_size > ipc::max_payload_size ||
            std::memchr(command.data.data(), '\0', command.data_size) != nullptr) {
            return;
        }
        const bool queued = queue_packet(
            reinterpret_cast<const char*>(command.data.data()), command.data_size);
        (void)queued;
        return;
    }
    if (command.type == ipc::command_type::publish_snapshot) {
        const bool applied = apply_snapshot_command(command);
        (void)applied;
        return;
    }
    if (command.type != ipc::command_type::apply_ui_diff) {
        // Unknown or unavailable commands are deliberately ignored (fail-open).
        return;
    }

    ui_work_item item{};
    item.feature = command.feature;
    if (!ui::wire::decode(command, item.batch)) {
        return;
    }
    if (!ui_commands_.try_push(item)) {
        ::InterlockedExchange(&ui_desynchronized_, 1);
        return;
    }
    wake_ui_thread_dispatcher();
}

void agent_runtime::pump_ui_commands() noexcept {
    if (::InterlockedExchange(&ui_desynchronized_, 0) != 0) {
        ui_renderer().reset();
    }

    ui_work_item item{};
    for (std::size_t count = 0; count < 256 && ui_commands_.try_pop(item); ++count) {
        const bool applied = ui_renderer().apply(item.feature, item.batch);
        (void)applied;
    }
    ui_renderer().retry();

    packet_work_item packet{};
    for (std::size_t count = 0; count < 32 && packet_commands_.try_pop(packet); ++count) {
        const bool sent = send_client_packet(packet.bytes.data(), packet.size);
        (void)sent;
        ::SecureZeroMemory(packet.bytes.data(), packet.bytes.size());
    }
}

} // namespace arcane::agent
