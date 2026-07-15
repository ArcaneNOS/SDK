#include "transport_runtime_internal.hpp"

#include <WinSock2.h>
#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <span>

namespace arcane::agent::transport::detail {

transport_connection* transport_runtime::connection_for(SOCKET socket) noexcept {
    socket_endpoint peer{};
    socket_endpoint local{};
    const bool peer_known = socket_io::peer(socket, peer);
    const bool local_known = socket_io::local(socket, local);
    ++generation_;
    if (generation_ == 0) {
        generation_ = 1;
    }
    for (transport_connection& connection : connections_) {
        if (connection.active() && connection.socket() == socket) {
            connection.update_endpoints(peer_known, peer, local_known, local);
            connection.touch(generation_);
            return &connection;
        }
    }
    for (transport_connection& connection : connections_) {
        if (!connection.active()) {
            connection.bind(socket, peer_known, peer, local_known, local, generation_);
            return &connection;
        }
    }
    auto oldest = std::min_element(
        connections_.begin(),
        connections_.end(),
        [](const transport_connection& left, const transport_connection& right) noexcept {
            return left.generation() < right.generation();
        });
    if (oldest == connections_.end()) {
        return nullptr;
    }
    oldest->bind(socket, peer_known, peer, local_known, local, generation_);
    return &*oldest;
}

bool transport_runtime::perform_handshake(
    transport_connection& connection,
    const std::array<std::byte, contracts::transport::server_hello_size>* initial) noexcept {
    std::array<std::byte, contracts::transport::server_hello_size> server_hello{};
    if (initial != nullptr) {
        server_hello = *initial;
    } else {
        const std::span<const std::byte> buffered = connection.raw_data();
        if (buffered.size() >= server_hello.size() ||
            (!buffered.empty() && !connection.validate_pre_handshake_prefix())) {
            connection.clear_crypto();
            ::WSASetLastError(WSAECONNABORTED);
            return false;
        }
        std::memcpy(server_hello.data(), buffered.data(), buffered.size());
        if (!sockets_.receive_exact(
                connection.socket(),
                std::span(server_hello).subspan(buffered.size()))) {
            connection.clear_crypto();
            return false;
        }
    }
    if (std::memcmp(
            server_hello.data(),
            contracts::transport::server_hello_magic.data(),
            contracts::transport::server_hello_magic.size()) != 0) {
        connection.clear_crypto();
        ::WSASetLastError(WSAECONNABORTED);
        return false;
    }

    std::array<std::byte, 32> challenge{};
    std::array<std::byte, 64> server_public{};
    std::memcpy(challenge.data(), server_hello.data() + 4, challenge.size());
    std::memcpy(server_public.data(), server_hello.data() + 36, server_public.size());
    std::array<std::byte, contracts::transport::client_hello_size> client_hello{};
    connection.clear_crypto();
    if (!crypto_.prepare_client_hello(
            challenge,
            server_public,
            client_hello,
            connection.session()) ||
        !sockets_.send_all(connection.socket(), client_hello)) {
        ::SecureZeroMemory(challenge.data(), challenge.size());
        ::SecureZeroMemory(server_public.data(), server_public.size());
        ::SecureZeroMemory(client_hello.data(), client_hello.size());
        connection.clear_crypto();
        return false;
    }

    std::array<std::byte, 30> acknowledgement_frame{};
    std::array<std::byte, contracts::transport::handshake_ack.size()> acknowledgement{};
    std::size_t acknowledgement_size = 0;
    const bool received = sockets_.receive_exact(connection.socket(), acknowledgement_frame);
    const bool opened = received && connection.session().open(
        acknowledgement_frame,
        acknowledgement,
        acknowledgement_size);
    const bool accepted = opened &&
        acknowledgement_size == contracts::transport::handshake_ack.size() &&
        acknowledgement == contracts::transport::handshake_ack;

    ::SecureZeroMemory(server_hello.data(), server_hello.size());
    ::SecureZeroMemory(challenge.data(), challenge.size());
    ::SecureZeroMemory(server_public.data(), server_public.size());
    ::SecureZeroMemory(client_hello.data(), client_hello.size());
    ::SecureZeroMemory(acknowledgement_frame.data(), acknowledgement_frame.size());
    ::SecureZeroMemory(acknowledgement.data(), acknowledgement.size());
    if (!accepted) {
        connection.clear_crypto();
        ::WSASetLastError(WSAECONNABORTED);
        return false;
    }
    connection.mark_handshake_complete();
    return true;
}

peek_result transport_runtime::pending_server_hello(
    SOCKET socket,
    std::array<std::byte, contracts::transport::server_hello_size>& output) noexcept {
    const wait_result ready = sockets_.wait_read(socket, 0);
    if (ready == wait_result::timed_out) {
        return peek_result::absent;
    }
    if (ready != wait_result::ready) {
        return peek_result::failed;
    }
    const int received = sockets_.receive_raw(
        socket,
        reinterpret_cast<char*>(output.data()),
        static_cast<int>(output.size()),
        MSG_PEEK);
    if (received == SOCKET_ERROR) {
        return ::WSAGetLastError() == WSAEWOULDBLOCK
            ? peek_result::absent
            : peek_result::failed;
    }
    if (received < static_cast<int>(output.size()) ||
        std::memcmp(
            output.data(),
            contracts::transport::server_hello_magic.data(),
            contracts::transport::server_hello_magic.size()) != 0) {
        return peek_result::absent;
    }
    return sockets_.receive_exact(socket, output)
        ? peek_result::present
        : peek_result::failed;
}

peek_result transport_runtime::peek_plaintext(
    transport_connection& connection,
    std::size_t requested,
    std::size_t& output_size) noexcept {
    output_size = 0;
    if (!connection.handshake_complete()) {
        return peek_result::absent;
    }
    const std::span<const std::byte> buffered = connection.raw_data();
    if (buffered.size() > raw_scratch_.size()) {
        return peek_result::failed;
    }
    std::memcpy(raw_scratch_.data(), buffered.data(), buffered.size());
    std::size_t candidate_size = buffered.size();
    if (candidate_size < raw_scratch_.size()) {
        const int received = sockets_.receive_raw(
            connection.socket(),
            reinterpret_cast<char*>(raw_scratch_.data() + candidate_size),
            static_cast<int>(raw_scratch_.size() - candidate_size),
            MSG_PEEK);
        if (received == SOCKET_ERROR) {
            if (::WSAGetLastError() != WSAEWOULDBLOCK) {
                return peek_result::failed;
            }
        } else if (received > 0) {
            candidate_size += static_cast<std::size_t>(received);
        }
    }

    std::uint64_t sequence = connection.session().receive_sequence();
    std::size_t processed = 0;
    while (processed < candidate_size && output_size < requested) {
        const std::span<const std::byte> candidate(
            raw_scratch_.data() + processed,
            candidate_size - processed);
        const buffered_frame frame = classify_frame(candidate);
        if (frame.kind == buffered_frame_kind::need_more) {
            break;
        }
        if (frame.kind != buffered_frame_kind::complete ||
            output_size > plaintext_scratch_.size()) {
            return peek_result::failed;
        }
        std::size_t opened = 0;
        if (!connection.session().open_at(
                candidate.first(frame.total_size),
                sequence,
                std::span<std::byte>(
                    plaintext_scratch_.data() + output_size,
                    plaintext_scratch_.size() - output_size),
                opened) || opened > plaintext_scratch_.size() - output_size) {
            return peek_result::failed;
        }
        output_size += opened;
        processed += frame.total_size;
    }
    ::SecureZeroMemory(raw_scratch_.data(), candidate_size);
    return output_size == 0 ? peek_result::absent : peek_result::present;
}

} // namespace arcane::agent::transport::detail
