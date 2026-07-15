#pragma once

#include <WinSock2.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <arcane/contracts/transport_contract.hpp>

#include "socket_io.hpp"
#include "transport_crypto.hpp"

namespace arcane::agent::transport {

enum class buffered_frame_kind : std::uint8_t {
    need_more,
    complete,
    invalid,
};

struct buffered_frame final {
    buffered_frame_kind kind = buffered_frame_kind::need_more;
    std::size_t total_size = 0;
};

[[nodiscard]] buffered_frame classify_frame(std::span<const std::byte> data) noexcept;

class transport_connection final {
public:
    transport_connection() noexcept = default;
    transport_connection(const transport_connection&) = delete;
    transport_connection& operator=(const transport_connection&) = delete;
    ~transport_connection() noexcept;

    [[nodiscard]] bool active() const noexcept;
    [[nodiscard]] SOCKET socket() const noexcept;
    [[nodiscard]] std::uint64_t generation() const noexcept;
    void touch(std::uint64_t generation) noexcept;

    void bind(
        SOCKET socket,
        bool peer_known,
        socket_endpoint peer,
        bool local_known,
        socket_endpoint local,
        std::uint64_t generation) noexcept;
    void update_endpoints(
        bool peer_known,
        socket_endpoint peer,
        bool local_known,
        socket_endpoint local) noexcept;
    void release() noexcept;
    void clear_crypto() noexcept;

    [[nodiscard]] bool handshake_complete() const noexcept;
    [[nodiscard]] bool first_receive_after_handshake() const noexcept;
    void clear_first_receive_after_handshake() noexcept;
    void mark_handshake_complete() noexcept;
    [[nodiscard]] session_aead& session() noexcept;
    [[nodiscard]] const session_aead& session() const noexcept;

    [[nodiscard]] bool begins_with_server_hello() const noexcept;
    [[nodiscard]] bool take_server_hello(
        std::span<std::byte, contracts::transport::server_hello_size> output) noexcept;
    [[nodiscard]] bool has_partial_frame() const noexcept;
    [[nodiscard]] bool has_deliverable_receive() const noexcept;
    [[nodiscard]] bool validate_pre_handshake_prefix() const noexcept;
    [[nodiscard]] bool process_frames() noexcept;

    [[nodiscard]] std::span<const std::byte> raw_data() const noexcept;
    [[nodiscard]] std::span<std::byte> raw_write_area(std::size_t requested_plaintext) noexcept;
    [[nodiscard]] bool commit_raw(std::size_t size) noexcept;
    [[nodiscard]] bool copy_plaintext(
        char* output,
        std::size_t requested,
        bool consume,
        int& copied) noexcept;

private:
    void drop_raw_prefix(std::size_t size) noexcept;

    SOCKET socket_ = INVALID_SOCKET;
    bool peer_known_ = false;
    socket_endpoint peer_{};
    bool local_known_ = false;
    socket_endpoint local_{};
    std::uint64_t generation_ = 0;
    bool handshake_complete_ = false;
    bool first_receive_after_handshake_ = false;
    session_aead session_{};
    std::array<std::byte, contracts::transport::maximum_frame_size> raw_{};
    std::size_t raw_size_ = 0;
    std::array<std::byte, contracts::transport::maximum_frame_size> plaintext_{};
    std::size_t plaintext_size_ = 0;
    std::size_t plaintext_offset_ = 0;
};

} // namespace arcane::agent::transport
