#pragma once

#include <Windows.h>

#include <cstdint>
#include <string_view>

#include <arcane/ipc/pipe_channel.hpp>
#include <arcane/memory/unique_handle.hpp>

namespace arcane::host {

class pipe_server final {
public:
    [[nodiscard]] bool create_and_accept(std::wstring_view name, DWORD expected_client_pid) noexcept;
    [[nodiscard]] ipc::io_result receive(ipc::received_frame& frame) noexcept;

    template <typename T>
    [[nodiscard]] ipc::io_result send(
        ipc::message_type type,
        std::uint64_t sequence,
        const T& payload) noexcept {
        return ipc::send_frame(
            pipe_.get(), type, sequence, payload, nullptr, write_event_.get());
    }

private:
    memory::unique_handle pipe_;
    memory::unique_handle read_event_;
    memory::unique_handle write_event_;
};

} // namespace arcane::host
