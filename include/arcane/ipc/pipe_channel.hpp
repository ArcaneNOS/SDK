#pragma once

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <type_traits>

#include <arcane/memory/unique_handle.hpp>
#include <arcane/ipc/protocol.hpp>

namespace arcane::ipc {

inline constexpr std::size_t max_wire_payload_size = sizeof(event_payload);

enum class io_result {
    success,
    closed,
    invalid_frame,
    system_error,
};

struct received_frame final {
    frame_header header{};
    std::array<std::byte, max_wire_payload_size> payload{};
};

inline io_result pipe_error_result(DWORD error) noexcept {
    return error == ERROR_BROKEN_PIPE || error == ERROR_PIPE_NOT_CONNECTED ||
            error == ERROR_NO_DATA || error == ERROR_OPERATION_ABORTED
        ? io_result::closed
        : io_result::system_error;
}

inline io_result finish_overlapped(
    HANDLE pipe,
    OVERLAPPED& operation,
    HANDLE completion_event,
    HANDLE cancel_event,
    DWORD& transferred) noexcept {
    const std::array<HANDLE, 2> waits{completion_event, cancel_event};
    const DWORD wait_count = cancel_event != nullptr && cancel_event != INVALID_HANDLE_VALUE
        ? 2U
        : 1U;
    const DWORD wait = ::WaitForMultipleObjects(wait_count, waits.data(), FALSE, INFINITE);
    if (wait == WAIT_OBJECT_0 + 1U) {
        (void)::CancelIoEx(pipe, &operation);
        (void)::GetOverlappedResult(pipe, &operation, &transferred, TRUE);
        return io_result::closed;
    }
    if (wait != WAIT_OBJECT_0) {
        (void)::CancelIoEx(pipe, &operation);
        (void)::GetOverlappedResult(pipe, &operation, &transferred, TRUE);
        return io_result::system_error;
    }
    if (::GetOverlappedResult(pipe, &operation, &transferred, FALSE) == FALSE) {
        return pipe_error_result(::GetLastError());
    }
    return io_result::success;
}

inline io_result write_exact(
    HANDLE pipe,
    const void* data,
    std::size_t size,
    HANDLE cancel_event = nullptr,
    HANDLE reusable_event = nullptr) noexcept {
    if (pipe == nullptr || pipe == INVALID_HANDLE_VALUE || data == nullptr) {
        return io_result::invalid_frame;
    }
    memory::unique_handle owned_event;
    HANDLE completion_event = reusable_event;
    if (completion_event == nullptr || completion_event == INVALID_HANDLE_VALUE) {
        owned_event.reset(::CreateEventW(nullptr, TRUE, FALSE, nullptr));
        if (!owned_event) {
            return io_result::system_error;
        }
        completion_event = owned_event.get();
    }
    const auto* cursor = static_cast<const std::byte*>(data);
    std::size_t remaining = size;
    while (remaining != 0) {
        if (cancel_event != nullptr && cancel_event != INVALID_HANDLE_VALUE &&
            ::WaitForSingleObject(cancel_event, 0) == WAIT_OBJECT_0) {
            return io_result::closed;
        }
        const DWORD chunk = remaining > MAXDWORD ? MAXDWORD : static_cast<DWORD>(remaining);
        (void)::ResetEvent(completion_event);
        OVERLAPPED operation{};
        operation.hEvent = completion_event;
        DWORD written = 0;
        if (::WriteFile(pipe, cursor, chunk, &written, &operation) == FALSE) {
            const DWORD error = ::GetLastError();
            if (error != ERROR_IO_PENDING) {
                return pipe_error_result(error);
            }
            const io_result result = finish_overlapped(
                pipe,
                operation,
                completion_event,
                cancel_event,
                written);
            if (result != io_result::success) {
                return result;
            }
        }
        if (written == 0) {
            return io_result::closed;
        }
        cursor += written;
        remaining -= written;
    }
    return io_result::success;
}

inline io_result read_exact(
    HANDLE pipe,
    void* data,
    std::size_t size,
    HANDLE cancel_event = nullptr,
    HANDLE reusable_event = nullptr) noexcept {
    if (pipe == nullptr || pipe == INVALID_HANDLE_VALUE || data == nullptr) {
        return io_result::invalid_frame;
    }
    memory::unique_handle owned_event;
    HANDLE completion_event = reusable_event;
    if (completion_event == nullptr || completion_event == INVALID_HANDLE_VALUE) {
        owned_event.reset(::CreateEventW(nullptr, TRUE, FALSE, nullptr));
        if (!owned_event) {
            return io_result::system_error;
        }
        completion_event = owned_event.get();
    }
    auto* cursor = static_cast<std::byte*>(data);
    std::size_t remaining = size;
    while (remaining != 0) {
        if (cancel_event != nullptr && cancel_event != INVALID_HANDLE_VALUE &&
            ::WaitForSingleObject(cancel_event, 0) == WAIT_OBJECT_0) {
            return io_result::closed;
        }
        const DWORD chunk = remaining > MAXDWORD ? MAXDWORD : static_cast<DWORD>(remaining);
        (void)::ResetEvent(completion_event);
        OVERLAPPED operation{};
        operation.hEvent = completion_event;
        DWORD read = 0;
        if (::ReadFile(pipe, cursor, chunk, &read, &operation) == FALSE) {
            const DWORD error = ::GetLastError();
            if (error != ERROR_IO_PENDING) {
                return pipe_error_result(error);
            }
            const io_result result = finish_overlapped(
                pipe,
                operation,
                completion_event,
                cancel_event,
                read);
            if (result != io_result::success) {
                return result;
            }
        }
        if (read == 0) {
            return io_result::closed;
        }
        cursor += read;
        remaining -= read;
    }
    return io_result::success;
}

inline io_result send_frame(
    HANDLE pipe,
    message_type type,
    std::uint64_t sequence,
    const void* payload,
    std::size_t payload_size,
    HANDLE cancel_event = nullptr,
    HANDLE reusable_event = nullptr) noexcept {
    if (pipe == nullptr || pipe == INVALID_HANDLE_VALUE || payload_size > max_wire_payload_size) {
        return io_result::invalid_frame;
    }
    frame_header header{};
    header.type = type;
    header.payload_size = static_cast<std::uint32_t>(payload_size);
    header.sequence = sequence;
    if (const io_result result = write_exact(
            pipe, &header, sizeof(header), cancel_event, reusable_event);
        result != io_result::success) {
        return result;
    }
    if (payload_size == 0) {
        return io_result::success;
    }
    return write_exact(pipe, payload, payload_size, cancel_event, reusable_event);
}

template <typename T>
inline io_result send_frame(
    HANDLE pipe,
    message_type type,
    std::uint64_t sequence,
    const T& payload,
    HANDLE cancel_event = nullptr,
    HANDLE reusable_event = nullptr) noexcept {
    static_assert(std::is_trivially_copyable_v<T>);
    return send_frame(
        pipe, type, sequence, &payload, sizeof(payload), cancel_event, reusable_event);
}

inline io_result receive_frame(
    HANDLE pipe,
    received_frame& frame,
    HANDLE cancel_event = nullptr,
    HANDLE reusable_event = nullptr) noexcept {
    frame = {};
    if (const io_result result = read_exact(
            pipe, &frame.header, sizeof(frame.header), cancel_event, reusable_event);
        result != io_result::success) {
        return result;
    }
    if (frame.header.magic != protocol_magic ||
        frame.header.major != protocol_major ||
        frame.header.payload_size > frame.payload.size()) {
        return io_result::invalid_frame;
    }
    if (frame.header.payload_size == 0) {
        return io_result::success;
    }
    return read_exact(
        pipe,
        frame.payload.data(),
        frame.header.payload_size,
        cancel_event,
        reusable_event);
}

template <typename T>
inline bool decode_payload(const received_frame& frame, T& value) noexcept {
    static_assert(std::is_trivially_copyable_v<T>);
    if (frame.header.payload_size != sizeof(T)) {
        return false;
    }
    std::memcpy(&value, frame.payload.data(), sizeof(T));
    return true;
}

} // namespace arcane::ipc
