#pragma once

#include <Windows.h>

#include <cstddef>
#include <cstdint>

#include <arcane/ipc/protocol.hpp>
#include <arcane/memory/fixed_mpsc_queue.hpp>
#include <arcane/memory/unique_handle.hpp>
#include <arcane/ui/wire.hpp>

#include "native_state_sampler.hpp"

namespace arcane::agent {

class pipe_client;

enum class runtime_state : LONG {
    dormant = 0,
    starting = 1,
    active = 2,
    degraded = 3,
    stopping = 4,
    stopped = 5,
};

class agent_runtime final {
public:
    agent_runtime() noexcept = default;
    agent_runtime(const agent_runtime&) = delete;
    agent_runtime& operator=(const agent_runtime&) = delete;

    [[nodiscard]] bool start(HMODULE module) noexcept;
    void stop() noexcept;
    [[nodiscard]] bool emit_packet(bool sent, const char* data, std::size_t size) noexcept;
    [[nodiscard]] bool emit_native_action(
        ipc::feature_id feature,
        std::uint32_t action,
        std::uint32_t argument) noexcept;
    [[nodiscard]] bool emit_lifecycle(ipc::lifecycle_event event) noexcept;
    [[nodiscard]] bool emit_state_sample(
        ipc::feature_id feature,
        const void* data,
        std::size_t size) noexcept;
    [[nodiscard]] bool queue_packet(const char* data, std::size_t size) noexcept;
    void pump_ui_commands() noexcept;
    [[nodiscard]] runtime_state state() const noexcept;

private:
    static DWORD WINAPI thread_entry(void* context) noexcept;
    static DWORD WINAPI command_thread_entry(void* context) noexcept;
    DWORD run() noexcept;
    void apply_command(const ipc::command_payload& command) noexcept;
    void set_state(runtime_state value) noexcept;

    HMODULE module_ = nullptr;
    memory::fixed_mpsc_queue<ipc::event_payload, 512> events_;
    struct ui_work_item final {
        ipc::feature_id feature{};
        ui::wire::diff_batch batch{};
    };
    static_assert(std::is_trivially_copyable_v<ui_work_item>);
    memory::fixed_mpsc_queue<ui_work_item, 256> ui_commands_;
    struct packet_work_item final {
        std::uint32_t size = 0;
        std::array<char, ipc::max_payload_size> bytes{};
    };
    static_assert(std::is_trivially_copyable_v<packet_work_item>);
    memory::fixed_mpsc_queue<packet_work_item, 64> packet_commands_;
    native_state_sampler native_state_sampler_;
    memory::unique_handle stop_event_;
    memory::unique_handle thread_;
    alignas(64) volatile LONG state_ = static_cast<LONG>(runtime_state::dormant);
    alignas(64) volatile LONG ui_desynchronized_ = 0;
};

[[nodiscard]] agent_runtime& runtime() noexcept;

} // namespace arcane::agent
