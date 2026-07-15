#include "transport_connection.hpp"

#include <Windows.h>

#include <algorithm>
#include <cstring>

namespace arcane::agent::transport {
namespace {

[[nodiscard]] std::uint16_t read_u16_be(const std::byte* input) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(input[0])) << 8U) |
        static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(input[1])));
}

} // namespace

buffered_frame classify_frame(std::span<const std::byte> data) noexcept {
    if (data.size() < 2) {
        return {};
    }
    const std::size_t wire_size = read_u16_be(data.data());
    if (wire_size < contracts::transport::minimum_wire_size) {
        return {buffered_frame_kind::invalid, 0};
    }
    const std::size_t total_size = 2 + wire_size;
    if (data.size() < total_size) {
        return {buffered_frame_kind::need_more, total_size};
    }
    return {buffered_frame_kind::complete, total_size};
}

transport_connection::~transport_connection() noexcept {
    release();
}

bool transport_connection::active() const noexcept {
    return socket_ != INVALID_SOCKET;
}

SOCKET transport_connection::socket() const noexcept {
    return socket_;
}

std::uint64_t transport_connection::generation() const noexcept {
    return generation_;
}

void transport_connection::touch(std::uint64_t generation) noexcept {
    generation_ = generation;
}

void transport_connection::bind(
    SOCKET socket,
    bool peer_known,
    socket_endpoint peer,
    bool local_known,
    socket_endpoint local,
    std::uint64_t generation) noexcept {
    release();
    socket_ = socket;
    peer_known_ = peer_known;
    peer_ = peer;
    local_known_ = local_known;
    local_ = local;
    generation_ = generation;
}

void transport_connection::update_endpoints(
    bool peer_known,
    socket_endpoint peer,
    bool local_known,
    socket_endpoint local) noexcept {
    const bool peer_changed = peer_known && peer_known_ &&
        (peer.address != peer_.address || peer.port != peer_.port);
    const bool local_changed = local_known && local_known_ &&
        (local.address != local_.address || local.port != local_.port);
    if (peer_changed || local_changed) {
        clear_crypto();
        peer_known_ = peer_known;
        peer_ = peer;
        local_known_ = local_known;
        local_ = local;
        return;
    }
    if (peer_known && !peer_known_) {
        peer_known_ = true;
        peer_ = peer;
    }
    if (local_known && !local_known_) {
        local_known_ = true;
        local_ = local;
    }
}

void transport_connection::release() noexcept {
    clear_crypto();
    socket_ = INVALID_SOCKET;
    peer_known_ = false;
    peer_ = {};
    local_known_ = false;
    local_ = {};
    generation_ = 0;
}

void transport_connection::clear_crypto() noexcept {
    session_.reset();
    handshake_complete_ = false;
    first_receive_after_handshake_ = false;
    ::SecureZeroMemory(raw_.data(), raw_.size());
    ::SecureZeroMemory(plaintext_.data(), plaintext_.size());
    raw_size_ = 0;
    plaintext_size_ = 0;
    plaintext_offset_ = 0;
}

bool transport_connection::handshake_complete() const noexcept {
    return handshake_complete_ && session_.initialized();
}

bool transport_connection::first_receive_after_handshake() const noexcept {
    return first_receive_after_handshake_;
}

void transport_connection::clear_first_receive_after_handshake() noexcept {
    first_receive_after_handshake_ = false;
}

void transport_connection::mark_handshake_complete() noexcept {
    handshake_complete_ = session_.initialized();
    first_receive_after_handshake_ = handshake_complete_;
    raw_size_ = 0;
    plaintext_size_ = 0;
    plaintext_offset_ = 0;
}

session_aead& transport_connection::session() noexcept {
    return session_;
}

const session_aead& transport_connection::session() const noexcept {
    return session_;
}

bool transport_connection::begins_with_server_hello() const noexcept {
    return raw_size_ >= contracts::transport::server_hello_size &&
        std::memcmp(
            raw_.data(),
            contracts::transport::server_hello_magic.data(),
            contracts::transport::server_hello_magic.size()) == 0;
}

bool transport_connection::take_server_hello(
    std::span<std::byte, contracts::transport::server_hello_size> output) noexcept {
    if (!begins_with_server_hello()) {
        return false;
    }
    std::memcpy(output.data(), raw_.data(), output.size());
    drop_raw_prefix(output.size());
    return true;
}

bool transport_connection::has_partial_frame() const noexcept {
    return raw_size_ != 0 &&
        classify_frame(raw_data()).kind == buffered_frame_kind::need_more;
}

bool transport_connection::has_deliverable_receive() const noexcept {
    if (plaintext_offset_ < plaintext_size_) {
        return true;
    }
    return handshake_complete() &&
        classify_frame(raw_data()).kind == buffered_frame_kind::complete;
}

bool transport_connection::validate_pre_handshake_prefix() const noexcept {
    if (raw_size_ == 0) {
        return true;
    }
    const std::size_t compared = std::min(
        raw_size_, contracts::transport::server_hello_magic.size());
    return std::memcmp(
        raw_.data(), contracts::transport::server_hello_magic.data(), compared) == 0;
}

bool transport_connection::process_frames() noexcept {
    if (!handshake_complete()) {
        return validate_pre_handshake_prefix();
    }
    std::size_t processed = 0;
    while (processed < raw_size_) {
        const std::span<const std::byte> candidate(
            raw_.data() + processed,
            raw_size_ - processed);
        const buffered_frame frame = classify_frame(candidate);
        if (frame.kind == buffered_frame_kind::need_more) {
            break;
        }
        if (frame.kind != buffered_frame_kind::complete ||
            plaintext_size_ > plaintext_.size()) {
            return false;
        }
        std::size_t opened = 0;
        if (!session_.open(
                candidate.first(frame.total_size),
                std::span<std::byte>(
                    plaintext_.data() + plaintext_size_,
                    plaintext_.size() - plaintext_size_),
                opened) || opened > plaintext_.size() - plaintext_size_) {
            return false;
        }
        plaintext_size_ += opened;
        processed += frame.total_size;
    }
    drop_raw_prefix(processed);
    return true;
}

std::span<const std::byte> transport_connection::raw_data() const noexcept {
    return {raw_.data(), raw_size_};
}

std::span<std::byte> transport_connection::raw_write_area(
    std::size_t requested_plaintext) noexcept {
    if (raw_size_ > raw_.size()) {
        return {};
    }
    const std::size_t available = raw_.size() - raw_size_;
    if (!handshake_complete()) {
        return {raw_.data() + raw_size_, available};
    }
    const std::size_t target = requested_plaintext + contracts::transport::frame_overhead;
    const std::size_t desired = raw_size_ < target ? target - raw_size_ : available;
    return {raw_.data() + raw_size_, std::min(desired, available)};
}

bool transport_connection::commit_raw(std::size_t size) noexcept {
    if (size > raw_.size() - raw_size_) {
        return false;
    }
    raw_size_ += size;
    return true;
}

bool transport_connection::copy_plaintext(
    char* output,
    std::size_t requested,
    bool consume,
    int& copied) noexcept {
    copied = 0;
    if (output == nullptr || requested == 0 || plaintext_offset_ >= plaintext_size_) {
        return false;
    }
    const std::size_t amount = std::min(requested, plaintext_size_ - plaintext_offset_);
    __try {
        std::memcpy(output, plaintext_.data() + plaintext_offset_, amount);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ::WSASetLastError(WSAEFAULT);
        copied = SOCKET_ERROR;
        return false;
    }
    if (consume) {
        plaintext_offset_ += amount;
        if (plaintext_offset_ == plaintext_size_) {
            ::SecureZeroMemory(plaintext_.data(), plaintext_size_);
            plaintext_offset_ = 0;
            plaintext_size_ = 0;
        }
    }
    copied = static_cast<int>(amount);
    return true;
}

void transport_connection::drop_raw_prefix(std::size_t size) noexcept {
    if (size == 0) {
        return;
    }
    if (size >= raw_size_) {
        ::SecureZeroMemory(raw_.data(), raw_size_);
        raw_size_ = 0;
        return;
    }
    const std::size_t remaining = raw_size_ - size;
    std::memmove(raw_.data(), raw_.data() + size, remaining);
    ::SecureZeroMemory(raw_.data() + remaining, size);
    raw_size_ = remaining;
}

} // namespace arcane::agent::transport
