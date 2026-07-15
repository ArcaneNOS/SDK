#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <span>

#include "transport/transport_connection.hpp"
#include "transport/transport_crypto.hpp"

int main() {
    using namespace arcane::agent::transport;

    transport_crypto crypto{};
    session_key_material material{};
    material.client_to_server_key.fill(std::byte{0x42});
    material.server_to_client_key.fill(std::byte{0x42});
    material.client_to_server_nonce = {
        std::byte{0x10}, std::byte{0x20}, std::byte{0x30}, std::byte{0x40}};
    material.server_to_client_nonce = material.client_to_server_nonce;
    if (!crypto.initialize()) {
        std::puts("transport crypto initialization failed");
        return 1;
    }

    transport_connection connection{};
    connection.bind(
        static_cast<SOCKET>(0x1234),
        true,
        {0x01020304U, 4000U},
        true,
        {0x05060708U, 5000U},
        1);
    if (!crypto.initialize_session(material, connection.session())) {
        std::puts("connection session initialization failed");
        return 2;
    }
    connection.mark_handshake_complete();

    session_aead sender{};
    if (!crypto.initialize_session(material, sender)) {
        std::puts("sender session initialization failed");
        return 3;
    }
    constexpr std::array<std::byte, 15> message{
        std::byte{'w'}, std::byte{'a'}, std::byte{'l'}, std::byte{'k'}, std::byte{' '},
        std::byte{'1'}, std::byte{'2'}, std::byte{' '}, std::byte{'3'}, std::byte{'4'},
        std::byte{' '}, std::byte{'5'}, std::byte{'6'}, std::byte{'7'}, std::byte{'8'}};
    std::array<std::byte, 64> frame{};
    std::size_t frame_size = 0;
    if (!sender.seal(message, frame, frame_size)) {
        std::puts("test frame seal failed");
        return 4;
    }
    std::span<std::byte> destination = connection.raw_write_area(message.size());
    if (destination.size() < frame_size) {
        std::puts("bounded receive destination was too small");
        return 5;
    }
    std::memcpy(destination.data(), frame.data(), frame_size - 1);
    if (!connection.commit_raw(frame_size - 1) || !connection.has_partial_frame() ||
        connection.has_deliverable_receive()) {
        std::puts("partial frame state mismatch");
        return 6;
    }
    destination = connection.raw_write_area(message.size());
    destination[0] = frame[frame_size - 1];
    if (!connection.commit_raw(1) || !connection.has_deliverable_receive() ||
        !connection.process_frames()) {
        std::puts("complete frame was not made deliverable");
        return 7;
    }
    std::array<char, message.size()> output{};
    int copied = 0;
    if (!connection.copy_plaintext(output.data(), output.size(), true, copied) ||
        copied != static_cast<int>(message.size()) ||
        std::memcmp(output.data(), message.data(), message.size()) != 0 ||
        connection.has_deliverable_receive()) {
        std::puts("plaintext delivery mismatch");
        return 8;
    }

    std::array<std::byte, arcane::contracts::transport::server_hello_size> hello{};
    std::memcpy(
        hello.data(),
        arcane::contracts::transport::server_hello_magic.data(),
        arcane::contracts::transport::server_hello_magic.size());
    connection.clear_crypto();
    destination = connection.raw_write_area(0x2000);
    std::memcpy(destination.data(), hello.data(), hello.size());
    if (!connection.commit_raw(hello.size()) || !connection.begins_with_server_hello()) {
        std::puts("server hello classification failed");
        return 9;
    }
    std::array<std::byte, arcane::contracts::transport::server_hello_size> extracted{};
    if (!connection.take_server_hello(extracted) || extracted != hello ||
        !connection.raw_data().empty()) {
        std::puts("server hello extraction failed");
        return 10;
    }

    if (!crypto.initialize_session(material, connection.session())) {
        return 11;
    }
    connection.mark_handshake_complete();
    connection.update_endpoints(
        true,
        {0x01020304U, 4001U},
        true,
        {0x05060708U, 5000U});
    if (connection.handshake_complete()) {
        std::puts("socket endpoint reuse did not clear session ownership");
        return 12;
    }

    std::puts("FOCUSED_TRANSPORT_CONNECTION=PASS");
    return 0;
}
