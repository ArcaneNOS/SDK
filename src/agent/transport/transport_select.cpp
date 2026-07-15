#include "transport_runtime_internal.hpp"

#include <WinSock2.h>
#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstddef>

namespace arcane::agent::transport::detail {

bool transport_runtime::fd_contains(const fd_set& set, SOCKET socket) noexcept {
    const u_int count = std::min<u_int>(set.fd_count, FD_SETSIZE);
    for (u_int index = 0; index < count; ++index) {
        if (set.fd_array[index] == socket) {
            return true;
        }
    }
    return false;
}

int transport_runtime::select(
    int count,
    fd_set* read,
    fd_set* write,
    fd_set* except,
    const timeval* timeout) noexcept {
    std::array<SOCKET, FD_SETSIZE> deliverable{};
    std::size_t deliverable_size = 0;
    select_function original = nullptr;
    {
        exclusive_lock guard(lock_);
        original = sockets_.select_callback();
        if (original == nullptr) {
            ::WSASetLastError(WSAENOTSOCK);
            return SOCKET_ERROR;
        }
        if (read != nullptr) {
            __try {
                const u_int descriptor_count = std::min<u_int>(read->fd_count, FD_SETSIZE);
                for (u_int index = 0;
                     index < descriptor_count && deliverable_size < deliverable.size();
                     ++index) {
                    const SOCKET socket = read->fd_array[index];
                    for (const transport_connection& connection : connections_) {
                        if (connection.active() && connection.socket() == socket &&
                            connection.has_deliverable_receive()) {
                            deliverable[deliverable_size++] = socket;
                            break;
                        }
                    }
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                ::WSASetLastError(WSAEFAULT);
                return SOCKET_ERROR;
            }
        }
    }

    timeval immediate{};
    const timeval* effective_timeout = deliverable_size == 0 ? timeout : &immediate;
    int result = original(count, read, write, except, effective_timeout);
    if (deliverable_size == 0 || read == nullptr) {
        return result;
    }
    __try {
        if (result == SOCKET_ERROR) {
            result = 0;
            read->fd_count = 0;
        }
        for (std::size_t index = 0; index < deliverable_size; ++index) {
            if (!fd_contains(*read, deliverable[index]) && read->fd_count < FD_SETSIZE) {
                read->fd_array[read->fd_count++] = deliverable[index];
                ++result;
            }
        }
        return result;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ::WSASetLastError(WSAEFAULT);
        return SOCKET_ERROR;
    }
}

} // namespace arcane::agent::transport::detail
