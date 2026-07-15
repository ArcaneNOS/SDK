#include "transport_runtime_internal.hpp"

#include <WinSock2.h>
#include <Windows.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <span>

namespace arcane::agent::transport::detail {
namespace {

[[nodiscard]] bool copy_to_user(char* output, const std::byte* input, std::size_t size) noexcept {
    if (output == nullptr || input == nullptr) {
        ::WSASetLastError(WSAEFAULT);
        return false;
    }
    __try {
        std::memcpy(output, input, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ::WSASetLastError(WSAEFAULT);
        return false;
    }
}

} // namespace

transport_runtime& runtime_instance() noexcept {
    static transport_runtime instance{};
    return instance;
}

int transport_runtime::send(
    SOCKET socket,
    const char* data,
    int size,
    int flags) noexcept {
    exclusive_lock guard(lock_);
    if (!sockets_.valid()) {
        ::WSASetLastError(WSAENOTSOCK);
        return SOCKET_ERROR;
    }
    if (socket_io::uses_legacy_loopback(socket)) {
        return sockets_.send_raw(socket, data, size, flags);
    }
    if (size == 0) {
        return 0;
    }
    if (size < 0 || data == nullptr) {
        ::WSASetLastError(WSAEFAULT);
        return SOCKET_ERROR;
    }
    if (flags != 0) {
        ::WSASetLastError(WSAEOPNOTSUPP);
        return SOCKET_ERROR;
    }
    if (static_cast<std::size_t>(size) > contracts::transport::maximum_plaintext_size) {
        ::WSASetLastError(WSAEMSGSIZE);
        return SOCKET_ERROR;
    }

    transport_connection* connection = connection_for(socket);
    if (connection == nullptr) {
        ::WSASetLastError(WSAENOBUFS);
        return SOCKET_ERROR;
    }
    if (connection->handshake_complete()) {
        std::array<std::byte, contracts::transport::server_hello_size> fresh_hello{};
        const peek_result pending = pending_server_hello(socket, fresh_hello);
        if (pending == peek_result::failed) {
            connection->clear_crypto();
            return SOCKET_ERROR;
        }
        if (pending == peek_result::present &&
            !perform_handshake(*connection, &fresh_hello)) {
            return SOCKET_ERROR;
        }
    }
    if (!connection->handshake_complete()) {
        std::array<std::byte, contracts::transport::server_hello_size> buffered_hello{};
        const bool buffered = connection->take_server_hello(buffered_hello);
        if (!perform_handshake(*connection, buffered ? &buffered_hello : nullptr)) {
            return SOCKET_ERROR;
        }
    }

    __try {
        std::memcpy(plaintext_scratch_.data(), data, static_cast<std::size_t>(size));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ::WSASetLastError(WSAEFAULT);
        return SOCKET_ERROR;
    }
    std::size_t frame_size = 0;
    const bool sealed = connection->session().seal(
        std::span<const std::byte>(plaintext_scratch_.data(), static_cast<std::size_t>(size)),
        frame_scratch_,
        frame_size);
    ::SecureZeroMemory(plaintext_scratch_.data(), static_cast<std::size_t>(size));
    if (!sealed || !sockets_.send_all(socket, std::span(frame_scratch_).first(frame_size))) {
        ::SecureZeroMemory(frame_scratch_.data(), frame_size);
        connection->clear_crypto();
        if (::WSAGetLastError() == 0) {
            ::WSASetLastError(WSAECONNABORTED);
        }
        return SOCKET_ERROR;
    }
    ::SecureZeroMemory(frame_scratch_.data(), frame_size);
    return size;
}

int transport_runtime::receive(
    SOCKET socket,
    char* data,
    int size,
    int flags) noexcept {
    exclusive_lock guard(lock_);
    if (!sockets_.valid()) {
        ::WSASetLastError(WSAENOTSOCK);
        return SOCKET_ERROR;
    }
    if (socket_io::uses_legacy_loopback(socket)) {
        return sockets_.receive_raw(socket, data, size, flags);
    }
    if (size == 0) {
        return 0;
    }
    if (size < 0 || data == nullptr) {
        ::WSASetLastError(WSAEFAULT);
        return SOCKET_ERROR;
    }
    const bool is_peek = (flags & MSG_PEEK) != 0;

    transport_connection* connection = connection_for(socket);
    if (connection == nullptr) {
        ::WSASetLastError(WSAENOBUFS);
        return SOCKET_ERROR;
    }
    if (is_peek) {
        int copied = 0;
        if (connection->copy_plaintext(data, static_cast<std::size_t>(size), false, copied)) {
            return copied;
        }
        if (copied == SOCKET_ERROR) {
            return SOCKET_ERROR;
        }
        std::size_t peeked_size = 0;
        const peek_result peeked = peek_plaintext(
            *connection, static_cast<std::size_t>(size), peeked_size);
        if (peeked == peek_result::failed) {
            ::SecureZeroMemory(plaintext_scratch_.data(), plaintext_scratch_.size());
            connection->clear_crypto();
            ::WSASetLastError(WSAECONNABORTED);
            return SOCKET_ERROR;
        }
        if (peeked == peek_result::present) {
            const std::size_t amount = std::min(peeked_size, static_cast<std::size_t>(size));
            const bool copied_to_user = copy_to_user(data, plaintext_scratch_.data(), amount);
            ::SecureZeroMemory(plaintext_scratch_.data(), peeked_size);
            return copied_to_user ? static_cast<int>(amount) : SOCKET_ERROR;
        }
        if (connection->handshake_complete()) {
            ::WSASetLastError(WSAEWOULDBLOCK);
            return SOCKET_ERROR;
        }
        return sockets_.receive_raw(socket, data, size, MSG_PEEK);
    }

    for (std::size_t iteration = 0; iteration < maximum_receive_iterations; ++iteration) {
        int copied = 0;
        if (connection->copy_plaintext(data, static_cast<std::size_t>(size), true, copied)) {
            return copied;
        }
        if (copied == SOCKET_ERROR) {
            return SOCKET_ERROR;
        }

        std::array<std::byte, contracts::transport::server_hello_size> server_hello{};
        if (connection->take_server_hello(server_hello)) {
            if (!perform_handshake(*connection, &server_hello)) {
                return SOCKET_ERROR;
            }
            continue;
        }
        if (!connection->process_frames()) {
            connection->clear_crypto();
            ::WSASetLastError(WSAECONNABORTED);
            return SOCKET_ERROR;
        }
        if (connection->copy_plaintext(data, static_cast<std::size_t>(size), true, copied)) {
            return copied;
        }
        if (copied == SOCKET_ERROR) {
            return SOCKET_ERROR;
        }

        std::span<std::byte> destination = connection->raw_write_area(
            static_cast<std::size_t>(size));
        if (destination.empty() ||
            destination.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            connection->clear_crypto();
            ::WSASetLastError(WSAENOBUFS);
            return SOCKET_ERROR;
        }
        const int received = sockets_.receive_raw(
            socket,
            reinterpret_cast<char*>(destination.data()),
            static_cast<int>(destination.size()),
            0);
        if (received <= 0) {
            const int error = received == SOCKET_ERROR ? ::WSAGetLastError() : 0;
            const bool should_wait = received == SOCKET_ERROR && error == WSAEWOULDBLOCK &&
                (connection->first_receive_after_handshake() || connection->has_partial_frame());
            if (should_wait) {
                connection->clear_first_receive_after_handshake();
                const wait_result ready = sockets_.wait_read(
                    socket, post_handshake_timeout_seconds);
                if (ready == wait_result::ready) {
                    continue;
                }
                ::WSASetLastError(
                    ready == wait_result::timed_out ? WSAEWOULDBLOCK : WSAECONNABORTED);
                return SOCKET_ERROR;
            }
            if (received == 0 || error != WSAEWOULDBLOCK) {
                connection->clear_crypto();
            }
            connection->clear_first_receive_after_handshake();
            return received;
        }
        connection->clear_first_receive_after_handshake();
        if (!connection->commit_raw(static_cast<std::size_t>(received))) {
            connection->clear_crypto();
            ::WSASetLastError(WSAENOBUFS);
            return SOCKET_ERROR;
        }
    }
    connection->clear_crypto();
    ::WSASetLastError(WSAECONNABORTED);
    return SOCKET_ERROR;
}

void transport_runtime::reset_sessions() noexcept {
    exclusive_lock guard(lock_);
    for (transport_connection& connection : connections_) {
        connection.release();
    }
    ::SecureZeroMemory(frame_scratch_.data(), frame_scratch_.size());
    ::SecureZeroMemory(raw_scratch_.data(), raw_scratch_.size());
    ::SecureZeroMemory(plaintext_scratch_.data(), plaintext_scratch_.size());
}

} // namespace arcane::agent::transport::detail
