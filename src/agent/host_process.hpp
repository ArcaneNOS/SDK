#pragma once

#include <Windows.h>

#include <array>
#include <cstddef>

#include <arcane/memory/unique_handle.hpp>

namespace arcane::agent {

struct host_session final {
    std::array<std::byte, 32> nonce{};
    std::array<wchar_t, 160> pipe_name{};
    memory::unique_handle process;
    memory::unique_handle job;
};

[[nodiscard]] bool launch_host(HMODULE agent_module, host_session& session) noexcept;

} // namespace arcane::agent
