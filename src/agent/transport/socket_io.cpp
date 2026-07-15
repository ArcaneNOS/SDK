#include "socket_io.hpp"

#include <WinSock2.h>

#include <algorithm>
#include <limits>

namespace arcane::agent::transport {
namespace {

constexpr long handshake_timeout_seconds = 15;

} // namespace

void socket_io::bind(
    send_function send,
    receive_function receive,
    select_function select) noexcept {
    send_ = send;
    receive_ = receive;
    select_ = select;
}

bool socket_io::valid() const noexcept {
    return send_ != nullptr && receive_ != nullptr && select_ != nullptr;
}

int socket_io::send_raw(
    SOCKET socket,
    const char* data,
    int size,
    int flags) const noexcept {
    if (send_ == nullptr) {
        ::WSASetLastError(WSAENOTSOCK);
        return SOCKET_ERROR;
    }
    return send_(socket, data, size, flags);
}

int socket_io::receive_raw(
    SOCKET socket,
    char* data,
    int size,
    int flags) const noexcept {
    if (receive_ == nullptr) {
        ::WSASetLastError(WSAENOTSOCK);
        return SOCKET_ERROR;
    }
    return receive_(socket, data, size, flags);
}

int socket_io::select_raw(
    int count,
    fd_set* read,
    fd_set* write,
    fd_set* except,
    const timeval* timeout) const noexcept {
    if (select_ == nullptr) {
        ::WSASetLastError(WSAENOTSOCK);
        return SOCKET_ERROR;
    }
    return select_(count, read, write, except, timeout);
}

wait_result socket_io::wait_read(SOCKET socket, long seconds) const noexcept {
    return wait(socket, false, seconds);
}

wait_result socket_io::wait_write(SOCKET socket, long seconds) const noexcept {
    return wait(socket, true, seconds);
}

wait_result socket_io::wait(SOCKET socket, bool write, long seconds) const noexcept {
    if (select_ == nullptr || socket == INVALID_SOCKET || seconds < 0) {
        return wait_result::failed;
    }
    fd_set descriptors{};
    descriptors.fd_count = 1;
    descriptors.fd_array[0] = socket;
    timeval timeout{seconds, 0};
    const int result = write
        ? select_(0, nullptr, &descriptors, nullptr, &timeout)
        : select_(0, &descriptors, nullptr, nullptr, &timeout);
    if (result == SOCKET_ERROR) {
        return wait_result::failed;
    }
    return result > 0 ? wait_result::ready : wait_result::timed_out;
}

bool socket_io::send_all(SOCKET socket, std::span<const std::byte> data) const noexcept {
    if (!valid() || data.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        ::WSASetLastError(WSAEINVAL);
        return false;
    }
    std::size_t sent = 0;
    while (sent < data.size()) {
        const int result = send_(
            socket,
            reinterpret_cast<const char*>(data.data() + sent),
            static_cast<int>(data.size() - sent),
            0);
        if (result > 0) {
            sent += static_cast<std::size_t>(result);
            continue;
        }
        if (result == 0) {
            ::WSASetLastError(WSAECONNRESET);
            return false;
        }
        const int error = ::WSAGetLastError();
        if (error == WSAEWOULDBLOCK) {
            const wait_result ready = wait_write(socket, handshake_timeout_seconds);
            if (ready == wait_result::ready) {
                continue;
            }
            if (ready == wait_result::timed_out) {
                ::WSASetLastError(WSAETIMEDOUT);
            }
        }
        return false;
    }
    return true;
}

bool socket_io::receive_exact(SOCKET socket, std::span<std::byte> data) const noexcept {
    if (!valid() || data.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        ::WSASetLastError(WSAEINVAL);
        return false;
    }
    std::size_t received = 0;
    while (received < data.size()) {
        const wait_result ready = wait_read(socket, handshake_timeout_seconds);
        if (ready != wait_result::ready) {
            if (ready == wait_result::timed_out) {
                ::WSASetLastError(WSAETIMEDOUT);
            }
            return false;
        }
        const int result = receive_(
            socket,
            reinterpret_cast<char*>(data.data() + received),
            static_cast<int>(data.size() - received),
            0);
        if (result > 0) {
            received += static_cast<std::size_t>(result);
            continue;
        }
        if (result == 0) {
            ::WSASetLastError(WSAECONNRESET);
            return false;
        }
        if (::WSAGetLastError() == WSAEWOULDBLOCK) {
            continue;
        }
        return false;
    }
    return true;
}

bool socket_io::peer(SOCKET socket, socket_endpoint& output) noexcept {
    sockaddr_in address{};
    int size = sizeof(address);
    if (::getpeername(
            socket,
            reinterpret_cast<sockaddr*>(&address),
            &size) != 0 || size < static_cast<int>(sizeof(address))) {
        return false;
    }
    output.address = address.sin_addr.S_un.S_addr;
    output.port = address.sin_port;
    return true;
}

bool socket_io::local(SOCKET socket, socket_endpoint& output) noexcept {
    sockaddr_in address{};
    int size = sizeof(address);
    if (::getsockname(
            socket,
            reinterpret_cast<sockaddr*>(&address),
            &size) != 0 || size < static_cast<int>(sizeof(address))) {
        return false;
    }
    output.address = address.sin_addr.S_un.S_addr;
    output.port = address.sin_port;
    return true;
}

bool socket_io::uses_legacy_loopback(SOCKET socket) noexcept {
    socket_endpoint endpoint{};
    if (!peer(socket, endpoint)) {
        return false;
    }
    const auto* bytes = reinterpret_cast<const unsigned char*>(&endpoint.address);
    return bytes[0] == 127;
}

} // namespace arcane::agent::transport
