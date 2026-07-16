#include "client_lifetime_pipe.hpp"

#include <algorithm>
#include <array>
#include <cwctype>

namespace arcane::agent {
namespace {

constexpr wchar_t lifetime_pipe_environment[] = L"ARCANE_CLIENT_LIFETIME_PIPE_NAME";
constexpr wchar_t named_pipe_prefix[] = L"\\\\.\\pipe\\";
constexpr DWORD connection_attempts = 50U;
constexpr DWORD retry_delay_ms = 100U;

client_lifetime_pipe process_lifetime_pipe;
SRWLOCK process_lifetime_pipe_lock = SRWLOCK_INIT;

class exclusive_lock final {
public:
    explicit exclusive_lock(SRWLOCK& lock) noexcept : lock_(lock) {
        ::AcquireSRWLockExclusive(&lock_);
    }
    exclusive_lock(const exclusive_lock&) = delete;
    exclusive_lock& operator=(const exclusive_lock&) = delete;
    ~exclusive_lock() noexcept { ::ReleaseSRWLockExclusive(&lock_); }

private:
    SRWLOCK& lock_;
};

[[nodiscard]] bool wait_before_retry(HANDLE stop_event) noexcept {
    if (stop_event == nullptr || stop_event == INVALID_HANDLE_VALUE) {
        ::Sleep(retry_delay_ms);
        return true;
    }
    return ::WaitForSingleObject(stop_event, retry_delay_ms) == WAIT_TIMEOUT;
}

} // namespace

bool build_client_lifetime_pipe_path(
    std::wstring_view pipe_name,
    std::array<wchar_t, client_lifetime_pipe_path_capacity>& output) noexcept {
    output.fill(L'\0');
    while (!pipe_name.empty() && std::iswspace(pipe_name.front()) != 0) {
        pipe_name.remove_prefix(1);
    }
    while (!pipe_name.empty() && std::iswspace(pipe_name.back()) != 0) {
        pipe_name.remove_suffix(1);
    }
    if (pipe_name.empty() || pipe_name.size() > client_lifetime_pipe_name_capacity ||
        std::any_of(pipe_name.begin(), pipe_name.end(), [](wchar_t character) noexcept {
            return character == L'\\' || character == L'/' || character == L'\0';
        })) {
        return false;
    }

    constexpr std::size_t prefix_length = std::size(named_pipe_prefix) - 1U;
    const std::size_t total_length = prefix_length + pipe_name.size();
    if (total_length + 1U > output.size()) {
        return false;
    }
    std::copy_n(named_pipe_prefix, prefix_length, output.begin());
    std::copy(pipe_name.begin(), pipe_name.end(), output.begin() + prefix_length);
    output[total_length] = L'\0';
    return true;
}

client_lifetime_pipe_result client_lifetime_pipe::connect_from_environment(
    HANDLE stop_event) noexcept {
    if (handle_) {
        return {client_lifetime_pipe_status::already_connected, ERROR_SUCCESS};
    }

    ::SetLastError(ERROR_SUCCESS);
    const DWORD required = ::GetEnvironmentVariableW(lifetime_pipe_environment, nullptr, 0);
    if (required == 0) {
        const DWORD error = ::GetLastError();
        return {
            error == ERROR_ENVVAR_NOT_FOUND
                ? client_lifetime_pipe_status::not_configured
                : client_lifetime_pipe_status::invalid_name,
            error,
        };
    }
    if (required > client_lifetime_pipe_name_capacity + 1U) {
        return {client_lifetime_pipe_status::invalid_name, ERROR_INVALID_NAME};
    }

    std::array<wchar_t, client_lifetime_pipe_name_capacity + 1U> pipe_name{};
    const DWORD length = ::GetEnvironmentVariableW(
        lifetime_pipe_environment,
        pipe_name.data(),
        static_cast<DWORD>(pipe_name.size()));
    if (length == 0 || length >= pipe_name.size()) {
        const DWORD error = ::GetLastError();
        return {
            client_lifetime_pipe_status::invalid_name,
            error != ERROR_SUCCESS ? error : ERROR_INVALID_NAME,
        };
    }

    std::array<wchar_t, client_lifetime_pipe_path_capacity> path{};
    if (!build_client_lifetime_pipe_path(
            std::wstring_view(pipe_name.data(), length), path)) {
        return {client_lifetime_pipe_status::invalid_name, ERROR_INVALID_NAME};
    }

    DWORD last_error = ERROR_PIPE_NOT_CONNECTED;
    for (DWORD attempt = 0; attempt < connection_attempts; ++attempt) {
        HANDLE handle = ::CreateFileW(
            path.data(),
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        if (handle != INVALID_HANDLE_VALUE) {
            handle_.reset(handle);
            return {client_lifetime_pipe_status::connected, ERROR_SUCCESS};
        }
        last_error = ::GetLastError();
        if (attempt + 1U < connection_attempts && !wait_before_retry(stop_event)) {
            return {client_lifetime_pipe_status::cancelled, ERROR_CANCELLED};
        }
    }
    return {client_lifetime_pipe_status::connection_failed, last_error};
}

client_lifetime_pipe_result connect_client_lifetime_pipe(HANDLE stop_event) noexcept {
    const exclusive_lock guard(process_lifetime_pipe_lock);
    return process_lifetime_pipe.connect_from_environment(stop_event);
}

} // namespace arcane::agent
