#pragma once

#include <WinSock2.h>

#include <cstddef>
#include <cstdint>
#include <span>

namespace arcane::agent::transport {

using send_function = int (WSAAPI*)(SOCKET, const char*, int, int);
using receive_function = int (WSAAPI*)(SOCKET, char*, int, int);
using select_function = int (WSAAPI*)(int, fd_set*, fd_set*, fd_set*, const timeval*);

struct socket_endpoint final {
    std::uint32_t address = 0;
    std::uint16_t port = 0;
};

enum class wait_result : std::uint8_t {
    failed,
    timed_out,
    ready,
};

class socket_io final {
public:
    void bind(
        send_function send,
        receive_function receive,
        select_function select) noexcept;
    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] select_function select_callback() const noexcept { return select_; }

    [[nodiscard]] int send_raw(
        SOCKET socket,
        const char* data,
        int size,
        int flags) const noexcept;
    [[nodiscard]] int receive_raw(
        SOCKET socket,
        char* data,
        int size,
        int flags) const noexcept;
    [[nodiscard]] int select_raw(
        int count,
        fd_set* read,
        fd_set* write,
        fd_set* except,
        const timeval* timeout) const noexcept;

    [[nodiscard]] wait_result wait_read(SOCKET socket, long seconds) const noexcept;
    [[nodiscard]] wait_result wait_write(SOCKET socket, long seconds) const noexcept;
    [[nodiscard]] bool send_all(SOCKET socket, std::span<const std::byte> data) const noexcept;
    [[nodiscard]] bool receive_exact(SOCKET socket, std::span<std::byte> data) const noexcept;

    [[nodiscard]] static bool peer(SOCKET socket, socket_endpoint& output) noexcept;
    [[nodiscard]] static bool local(SOCKET socket, socket_endpoint& output) noexcept;
    [[nodiscard]] static bool uses_legacy_loopback(SOCKET socket) noexcept;

private:
    [[nodiscard]] wait_result wait(SOCKET socket, bool write, long seconds) const noexcept;

    send_function send_ = nullptr;
    receive_function receive_ = nullptr;
    select_function select_ = nullptr;
};

} // namespace arcane::agent::transport
