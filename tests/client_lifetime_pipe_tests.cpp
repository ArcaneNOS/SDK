#include <Windows.h>

#include <array>
#include <cstdio>
#include <string>

#include "client_lifetime_pipe.hpp"

namespace {

constexpr wchar_t environment_name[] = L"ARCANE_CLIENT_LIFETIME_PIPE_NAME";

class environment_guard final {
public:
    environment_guard() noexcept {
        const DWORD required = ::GetEnvironmentVariableW(environment_name, nullptr, 0);
        if (required == 0) {
            return;
        }
        previous_.resize(required);
        const DWORD copied = ::GetEnvironmentVariableW(
            environment_name, previous_.data(), required);
        had_value_ = copied + 1U == required;
        previous_.resize(copied);
    }

    environment_guard(const environment_guard&) = delete;
    environment_guard& operator=(const environment_guard&) = delete;

    ~environment_guard() noexcept {
        (void)::SetEnvironmentVariableW(
            environment_name, had_value_ ? previous_.c_str() : nullptr);
    }

private:
    std::wstring previous_;
    bool had_value_ = false;
};

[[nodiscard]] bool expect(bool condition, const char* message) noexcept {
    if (!condition) {
        std::fprintf(stderr, "FAILED: %s\n", message);
    }
    return condition;
}

} // namespace

int main() {
    using namespace arcane::agent;
    bool ok = true;

    std::array<wchar_t, client_lifetime_pipe_path_capacity> path{};
    ok &= expect(
        build_client_lifetime_pipe_path(L" ArcaneClientLifetime-account-123 ", path) &&
            std::wstring_view(path.data()) ==
                L"\\\\.\\pipe\\ArcaneClientLifetime-account-123",
        "valid names must use the Win32 named-pipe namespace and trim whitespace");
    ok &= expect(
        !build_client_lifetime_pipe_path(L"Arcane\\bad", path) &&
            !build_client_lifetime_pipe_path(L"../bad", path) &&
            !build_client_lifetime_pipe_path(L"   ", path),
        "empty names and path separators must be rejected");

    const environment_guard restore_environment;
    (void)::SetEnvironmentVariableW(environment_name, nullptr);
    client_lifetime_pipe absent;
    ok &= expect(
        absent.connect_from_environment().status ==
            client_lifetime_pipe_status::not_configured,
        "missing launcher environment must remain an optional no-op");

    std::array<wchar_t, 128> pipe_name{};
    (void)::swprintf_s(
        pipe_name.data(), pipe_name.size(),
        L"ArcaneClientLifetime-test-%lu-%llu",
        ::GetCurrentProcessId(),
        static_cast<unsigned long long>(::GetTickCount64()));
    ok &= expect(
        build_client_lifetime_pipe_path(pipe_name.data(), path),
        "generated integration-test pipe name must be valid");

    HANDLE server = ::CreateNamedPipeW(
        path.data(),
        PIPE_ACCESS_DUPLEX,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
        1,
        64,
        64,
        0,
        nullptr);
    ok &= expect(server != INVALID_HANDLE_VALUE, "test named-pipe server must be created");
    if (server != INVALID_HANDLE_VALUE) {
        (void)::SetEnvironmentVariableW(environment_name, pipe_name.data());
        {
            client_lifetime_pipe connection;
            const client_lifetime_pipe_result connected =
                connection.connect_from_environment();
            ok &= expect(
                connected.status == client_lifetime_pipe_status::connected &&
                    connection.connected(),
                "SDK must connect to the launcher lifetime pipe");
            const BOOL accepted = ::ConnectNamedPipe(server, nullptr);
            ok &= expect(
                accepted != FALSE || ::GetLastError() == ERROR_PIPE_CONNECTED,
                "launcher server must observe the SDK client connection");
            DWORD available = 0;
            ok &= expect(
                ::PeekNamedPipe(server, nullptr, 0, nullptr, &available, nullptr) != FALSE,
                "lifetime pipe must remain connected while the SDK lease is alive");
        }
        ::SetLastError(ERROR_SUCCESS);
        DWORD available = 0;
        const BOOL still_connected =
            ::PeekNamedPipe(server, nullptr, 0, nullptr, &available, nullptr);
        ok &= expect(
            still_connected == FALSE && ::GetLastError() == ERROR_BROKEN_PIPE,
            "launcher must observe EOF only after the SDK lease is released");
        (void)::DisconnectNamedPipe(server);
        ::CloseHandle(server);
    }

    return ok ? 0 : 1;
}
