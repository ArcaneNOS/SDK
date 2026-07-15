#include <Windows.h>

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <string>
#include <thread>

#include <arcane/ipc/pipe_channel.hpp>
#include <arcane/memory/unique_handle.hpp>

constexpr std::size_t frame_count = 96U;

int main() {
    using arcane::ipc::command_payload;
    using arcane::ipc::event_payload;
    using arcane::ipc::io_result;
    using arcane::ipc::message_type;
    using arcane::ipc::received_frame;
    using arcane::memory::unique_handle;

    const std::wstring pipe_name = L"\\\\.\\pipe\\arcane-sdk-duplex-test-" +
        std::to_wstring(::GetCurrentProcessId()) + L"-" +
        std::to_wstring(::GetTickCount64());
    unique_handle server{::CreateNamedPipeW(
        pipe_name.c_str(),
        PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE | FILE_FLAG_OVERLAPPED,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        1,
        4'096,
        4'096,
        5'000,
        nullptr)};
    unique_handle connect_event{::CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    if (!server || !connect_event) {
        std::puts("pipe server setup failed");
        return 1;
    }

    OVERLAPPED pending_connection{};
    pending_connection.hEvent = connect_event.get();
    const BOOL connected_immediately = ::ConnectNamedPipe(server.get(), &pending_connection);
    const DWORD connection_error = connected_immediately != FALSE
        ? ERROR_SUCCESS
        : ::GetLastError();
    if (connected_immediately == FALSE && connection_error != ERROR_IO_PENDING &&
        connection_error != ERROR_PIPE_CONNECTED) {
        std::puts("pipe accept start failed");
        return 2;
    }

    unique_handle client{::CreateFileW(
        pipe_name.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED,
        nullptr)};
    if (!client) {
        std::puts("pipe client connect failed");
        return 3;
    }
    if (connection_error == ERROR_IO_PENDING) {
        if (::WaitForSingleObject(connect_event.get(), 5'000) != WAIT_OBJECT_0) {
            (void)::CancelIoEx(server.get(), &pending_connection);
            std::puts("pipe accept timed out");
            return 4;
        }
        DWORD transferred = 0;
        if (::GetOverlappedResult(
                server.get(), &pending_connection, &transferred, FALSE) == FALSE) {
            std::puts("pipe accept completion failed");
            return 5;
        }
    }

    unique_handle cancel_event{::CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    unique_handle finished_event{::CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    unique_handle server_read_event{::CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    unique_handle server_write_event{::CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    unique_handle client_read_event{::CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    unique_handle client_write_event{::CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    if (!cancel_event || !finished_event || !server_read_event || !server_write_event ||
        !client_read_event || !client_write_event) {
        std::puts("pipe I/O event setup failed");
        return 6;
    }

    std::atomic<bool> failed{false};
    std::atomic<std::size_t> commands_read{0};
    std::atomic<std::size_t> events_read{0};
    command_payload command{};
    command.type = arcane::ipc::command_type::apply_ui_diff;
    command.feature = arcane::ipc::feature_id::community_quests;
    command.data_size = static_cast<std::uint32_t>(command.data.size());
    command.data.fill(std::byte{0x4A});
    event_payload event{};
    event.type = arcane::ipc::event_type::packet_received;
    event.feature = arcane::ipc::feature_id::packet_bridge;
    event.data_size = static_cast<std::uint32_t>(event.data.size());
    event.data.fill(std::byte{0x35});

    std::thread command_reader([&]() {
        for (std::size_t index = 0; index < frame_count; ++index) {
            received_frame frame{};
            if (arcane::ipc::receive_frame(
                    client.get(), frame, cancel_event.get(), client_read_event.get()) !=
                    io_result::success ||
                frame.header.type != message_type::command ||
                frame.header.payload_size != sizeof(command_payload)) {
                failed.store(true, std::memory_order_release);
                return;
            }
            commands_read.fetch_add(1U, std::memory_order_relaxed);
        }
    });

    std::thread server_worker([&]() {
        for (std::size_t index = 0; index < frame_count; ++index) {
            if (arcane::ipc::send_frame(
                    server.get(),
                    message_type::command,
                    index + 1U,
                    command,
                    cancel_event.get(),
                    server_write_event.get()) != io_result::success) {
                failed.store(true, std::memory_order_release);
                return;
            }
        }
        for (std::size_t index = 0; index < frame_count; ++index) {
            received_frame frame{};
            if (arcane::ipc::receive_frame(
                    server.get(), frame, cancel_event.get(), server_read_event.get()) !=
                    io_result::success ||
                frame.header.type != message_type::event ||
                frame.header.payload_size != sizeof(event_payload)) {
                failed.store(true, std::memory_order_release);
                return;
            }
            events_read.fetch_add(1U, std::memory_order_relaxed);
        }
    });

    std::thread watchdog([&]() {
        if (::WaitForSingleObject(finished_event.get(), 10'000) == WAIT_TIMEOUT) {
            failed.store(true, std::memory_order_release);
            (void)::SetEvent(cancel_event.get());
            (void)::CancelIoEx(client.get(), nullptr);
            (void)::CancelIoEx(server.get(), nullptr);
        }
    });

    for (std::size_t index = 0; index < frame_count; ++index) {
        if (arcane::ipc::send_frame(
                client.get(),
                message_type::event,
                index + 1U,
                event,
                cancel_event.get(),
                client_write_event.get()) != io_result::success) {
            failed.store(true, std::memory_order_release);
            break;
        }
    }

    command_reader.join();
    server_worker.join();
    (void)::SetEvent(finished_event.get());
    watchdog.join();

    if (failed.load(std::memory_order_acquire) || commands_read.load() != frame_count ||
        events_read.load() != frame_count) {
        std::printf(
            "duplex saturation failed commands=%zu events=%zu\n",
            commands_read.load(),
            events_read.load());
        return 7;
    }

    std::puts("FOCUSED_PIPE_DUPLEX=PASS");
    return 0;
}
