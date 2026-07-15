#pragma once

#include <Windows.h>

#include <array>
#include <cstddef>

#include <arcane/ipc/protocol.hpp>
#include <arcane/memory/unique_handle.hpp>

#include "host_process.hpp"

namespace arcane::agent {

class pipe_client final {
public:
    enum class command_read_result {
        command,
        shutdown,
        disconnected,
    };

    [[nodiscard]] bool connect(
        const host_session& session,
        const std::array<std::byte, 32>& hash,
        HANDLE stop_event) noexcept;
    [[nodiscard]] bool send_event(const ipc::event_payload& event) noexcept;
    [[nodiscard]] bool send_heartbeat(std::uint32_t dropped) noexcept;
    [[nodiscard]] command_read_result read_command(ipc::command_payload& command) noexcept;
    void cancel_pending_io() noexcept;
    void close() noexcept {
        pipe_.reset();
        read_event_.reset();
        write_event_.reset();
        stop_event_ = nullptr;
    }
    [[nodiscard]] bool connected() const noexcept { return static_cast<bool>(pipe_); }

private:
    memory::unique_handle pipe_;
    memory::unique_handle read_event_;
    memory::unique_handle write_event_;
    HANDLE stop_event_ = nullptr;
    std::uint64_t sequence_ = 1;
};

} // namespace arcane::agent
