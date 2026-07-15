#pragma once

#include <Windows.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>

namespace arcane::host {

struct host_options final {
    std::wstring pipe_name;
    std::wstring config_path;
    std::array<std::byte, 32> nonce{};
    DWORD game_pid = 0;
};

[[nodiscard]] std::optional<host_options> parse_command_line(int argc, wchar_t** argv);

} // namespace arcane::host
