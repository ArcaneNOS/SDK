#include "pipe_server.hpp"

#include <sddl.h>

#include <array>
#include <string>

namespace arcane::host {
namespace {

class local_memory final {
public:
    ~local_memory() noexcept {
        if (value != nullptr) {
            ::LocalFree(value);
        }
    }
    void* value = nullptr;
};

} // namespace

bool pipe_server::create_and_accept(std::wstring_view name, DWORD expected_client_pid) noexcept {
    local_memory descriptor;
    if (::ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;;GA;;;SY)(A;;GA;;;OW)",
            SDDL_REVISION_1,
            &descriptor.value,
            nullptr) == FALSE) {
        return false;
    }

    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = descriptor.value;
    attributes.bInheritHandle = FALSE;

    const std::wstring owned_name(name);
    pipe_.reset(::CreateNamedPipeW(
        owned_name.c_str(),
        PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE | FILE_FLAG_OVERLAPPED,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        1,
        64 * 1024,
        64 * 1024,
        5'000,
        &attributes));
    if (!pipe_) {
        return false;
    }
    read_event_.reset(::CreateEventW(nullptr, TRUE, FALSE, nullptr));
    write_event_.reset(::CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!read_event_ || !write_event_) {
        pipe_.reset();
        read_event_.reset();
        write_event_.reset();
        return false;
    }

    memory::unique_handle connected_event{
        ::CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    if (!connected_event) {
        pipe_.reset();
        return false;
    }
    OVERLAPPED connection{};
    connection.hEvent = connected_event.get();
    if (::ConnectNamedPipe(pipe_.get(), &connection) == FALSE) {
        const DWORD error = ::GetLastError();
        if (error == ERROR_IO_PENDING) {
            if (::WaitForSingleObject(connected_event.get(), 15'000) != WAIT_OBJECT_0) {
                (void)::CancelIoEx(pipe_.get(), &connection);
                DWORD ignored = 0;
                (void)::GetOverlappedResult(pipe_.get(), &connection, &ignored, TRUE);
                pipe_.reset();
                return false;
            }
            DWORD transferred = 0;
            if (::GetOverlappedResult(
                    pipe_.get(), &connection, &transferred, FALSE) == FALSE) {
                pipe_.reset();
                return false;
            }
        } else if (error != ERROR_PIPE_CONNECTED) {
            pipe_.reset();
            return false;
        }
    }

    ULONG client_pid = 0;
    if (::GetNamedPipeClientProcessId(pipe_.get(), &client_pid) == FALSE ||
        client_pid != expected_client_pid) {
        ::DisconnectNamedPipe(pipe_.get());
        pipe_.reset();
        return false;
    }
    return true;
}

ipc::io_result pipe_server::receive(ipc::received_frame& frame) noexcept {
    return ipc::receive_frame(pipe_.get(), frame, nullptr, read_event_.get());
}

} // namespace arcane::host
