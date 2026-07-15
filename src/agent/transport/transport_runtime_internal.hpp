#pragma once

#include <WinSock2.h>
#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include <arcane/contracts/transport_contract.hpp>

#include "socket_io.hpp"
#include "transport_connection.hpp"
#include "transport_crypto.hpp"

namespace arcane::agent::transport::detail {

inline constexpr std::size_t maximum_connections = 8;
inline constexpr long post_handshake_timeout_seconds = 5;
inline constexpr std::size_t maximum_receive_iterations = 64;

enum class peek_result : std::uint8_t {
    failed,
    absent,
    present,
};

class exclusive_lock final {
public:
    explicit exclusive_lock(SRWLOCK& lock) noexcept : lock_(&lock) {
        ::AcquireSRWLockExclusive(lock_);
    }
    exclusive_lock(const exclusive_lock&) = delete;
    exclusive_lock& operator=(const exclusive_lock&) = delete;
    ~exclusive_lock() noexcept {
        ::ReleaseSRWLockExclusive(lock_);
    }

private:
    SRWLOCK* lock_;
};

class transport_runtime final {
public:
    [[nodiscard]] bool install() noexcept;
    void reset_sessions() noexcept;
    [[nodiscard]] int send(SOCKET socket, const char* data, int size, int flags) noexcept;
    [[nodiscard]] int receive(SOCKET socket, char* data, int size, int flags) noexcept;
    [[nodiscard]] int select(
        int count,
        fd_set* read,
        fd_set* write,
        fd_set* except,
        const timeval* timeout) noexcept;

private:
    [[nodiscard]] transport_connection* connection_for(SOCKET socket) noexcept;
    [[nodiscard]] bool perform_handshake(
        transport_connection& connection,
        const std::array<std::byte, contracts::transport::server_hello_size>* initial) noexcept;
    [[nodiscard]] peek_result pending_server_hello(
        SOCKET socket,
        std::array<std::byte, contracts::transport::server_hello_size>& output) noexcept;
    [[nodiscard]] peek_result peek_plaintext(
        transport_connection& connection,
        std::size_t requested,
        std::size_t& output_size) noexcept;
    [[nodiscard]] static bool fd_contains(const fd_set& set, SOCKET socket) noexcept;

    SRWLOCK lock_{};
    socket_io sockets_{};
    transport_crypto crypto_{};
    std::array<transport_connection, maximum_connections> connections_{};
    std::uint64_t generation_ = 0;
    std::array<std::byte, contracts::transport::maximum_frame_size> frame_scratch_{};
    std::array<std::byte, contracts::transport::maximum_frame_size> raw_scratch_{};
    std::array<std::byte, contracts::transport::maximum_frame_size> plaintext_scratch_{};
};

[[nodiscard]] transport_runtime& runtime_instance() noexcept;

} // namespace arcane::agent::transport::detail
