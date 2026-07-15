#include "pipe_client.hpp"

#include <arcane/ipc/pipe_channel.hpp>

namespace arcane::agent {

bool pipe_client::connect(
    const host_session& session,
    const std::array<std::byte, 32>& hash,
    HANDLE stop_event) noexcept {
    if (stop_event == nullptr || stop_event == INVALID_HANDLE_VALUE) {
        return false;
    }
    stop_event_ = stop_event;
    read_event_.reset(::CreateEventW(nullptr, TRUE, FALSE, nullptr));
    write_event_.reset(::CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!read_event_ || !write_event_) {
        close();
        return false;
    }
    constexpr DWORD timeout_ms = 15'000;
    const ULONGLONG deadline = ::GetTickCount64() + timeout_ms;
    while (::GetTickCount64() < deadline) {
        if (::WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0) {
            return false;
        }
        if (::WaitNamedPipeW(session.pipe_name.data(), 250) != FALSE) {
            break;
        }
        if (::WaitForSingleObject(session.process.get(), 0) == WAIT_OBJECT_0) {
            return false;
        }
    }
    if (::WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0) {
        return false;
    }

    pipe_.reset(::CreateFileW(
        session.pipe_name.data(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr));
    if (!pipe_) {
        return false;
    }

    ipc::handshake_payload handshake{};
    handshake.nonce = session.nonce;
    handshake.client_sha256 = hash;
    handshake.host_pid = ::GetProcessId(session.process.get());
    handshake.game_pid = ::GetCurrentProcessId();
    handshake.agent_build = 1;
    handshake.capability_bits = 0;
    if (ipc::send_frame(
            pipe_.get(), ipc::message_type::handshake, sequence_++, handshake,
            stop_event_, write_event_.get()) !=
        ipc::io_result::success) {
        close();
        return false;
    }

    ipc::received_frame response{};
    if (ipc::receive_frame(
            pipe_.get(), response, stop_event_, read_event_.get()) != ipc::io_result::success ||
        response.header.type != ipc::message_type::handshake_result ||
        response.header.payload_size != sizeof(std::uint32_t)) {
        close();
        return false;
    }
    std::uint32_t accepted = 0;
    std::memcpy(&accepted, response.payload.data(), sizeof(accepted));
    if (accepted != 1) {
        close();
        return false;
    }
    return true;
}

bool pipe_client::send_event(const ipc::event_payload& event) noexcept {
    if (!pipe_) {
        return false;
    }
    return ipc::send_frame(
        pipe_.get(), ipc::message_type::event, sequence_++, event,
        stop_event_, write_event_.get()) ==
        ipc::io_result::success;
}

bool pipe_client::send_heartbeat(std::uint32_t dropped) noexcept {
    return pipe_ &&
        ipc::send_frame(
            pipe_.get(), ipc::message_type::heartbeat, sequence_++, dropped,
            stop_event_, write_event_.get()) ==
            ipc::io_result::success;
}

pipe_client::command_read_result pipe_client::read_command(
    ipc::command_payload& command) noexcept {
    if (!pipe_) {
        return command_read_result::disconnected;
    }

    ipc::received_frame frame{};
    if (ipc::receive_frame(
            pipe_.get(), frame, stop_event_, read_event_.get()) != ipc::io_result::success) {
        return command_read_result::disconnected;
    }
    if (frame.header.type == ipc::message_type::shutdown) {
        return command_read_result::shutdown;
    }
    if (frame.header.type != ipc::message_type::command ||
        !ipc::decode_payload(frame, command)) {
        return command_read_result::disconnected;
    }
    return command_read_result::command;
}

void pipe_client::cancel_pending_io() noexcept {
    if (pipe_) {
        (void)::CancelIoEx(pipe_.get(), nullptr);
    }
}

} // namespace arcane::agent
