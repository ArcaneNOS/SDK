#pragma once

#include <Windows.h>

#include <array>
#include <cstddef>
#include <string_view>

#include <arcane/memory/unique_handle.hpp>

namespace arcane::agent {

inline constexpr std::size_t client_lifetime_pipe_name_capacity = 240U;
inline constexpr std::size_t client_lifetime_pipe_path_capacity =
    client_lifetime_pipe_name_capacity + 10U;

enum class client_lifetime_pipe_status {
    not_configured,
    connected,
    already_connected,
    invalid_name,
    connection_failed,
    cancelled,
};

struct client_lifetime_pipe_result final {
    client_lifetime_pipe_status status = client_lifetime_pipe_status::not_configured;
    DWORD error = ERROR_SUCCESS;
};

[[nodiscard]] bool build_client_lifetime_pipe_path(
    std::wstring_view pipe_name,
    std::array<wchar_t, client_lifetime_pipe_path_capacity>& output) noexcept;

class client_lifetime_pipe final {
public:
    client_lifetime_pipe() noexcept = default;
    client_lifetime_pipe(const client_lifetime_pipe&) = delete;
    client_lifetime_pipe& operator=(const client_lifetime_pipe&) = delete;

    [[nodiscard]] client_lifetime_pipe_result connect_from_environment(
        HANDLE stop_event = nullptr) noexcept;
    [[nodiscard]] bool connected() const noexcept { return static_cast<bool>(handle_); }

private:
    memory::unique_handle handle_;
};

// The returned connection is stored in process-wide agent state and is not
// released by the normal SDK runtime shutdown path. This mirrors the launcher
// contract: the server end observes EOF only when Arcane exits (or the DLL is
// explicitly unloaded).
[[nodiscard]] client_lifetime_pipe_result connect_client_lifetime_pipe(
    HANDLE stop_event = nullptr) noexcept;

} // namespace arcane::agent
