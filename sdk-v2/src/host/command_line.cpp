#include "command_line.hpp"

#include <charconv>
#include <cstdint>
#include <string_view>

namespace arcane::host {
namespace {

bool decode_nonce(std::wstring_view text, std::array<std::byte, 32>& output) noexcept {
    if (text.size() != output.size() * 2) {
        return false;
    }
    auto nibble = [](wchar_t value) noexcept -> int {
        if (value >= L'0' && value <= L'9') return value - L'0';
        if (value >= L'A' && value <= L'F') return value - L'A' + 10;
        if (value >= L'a' && value <= L'f') return value - L'a' + 10;
        return -1;
    };
    for (std::size_t index = 0; index < output.size(); ++index) {
        const int high = nibble(text[index * 2]);
        const int low = nibble(text[index * 2 + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        output[index] = static_cast<std::byte>((high << 4) | low);
    }
    return true;
}

bool parse_pid(std::wstring_view text, DWORD& output) noexcept {
    std::uint64_t value = 0;
    if (text.empty()) {
        return false;
    }
    for (const wchar_t character : text) {
        if (character < L'0' || character > L'9') {
            return false;
        }
        value = value * 10 + static_cast<unsigned>(character - L'0');
        if (value > MAXDWORD) {
            return false;
        }
    }
    output = static_cast<DWORD>(value);
    return output != 0;
}

} // namespace

std::optional<host_options> parse_command_line(int argc, wchar_t** argv) {
    host_options options{};
    bool has_pipe = false;
    bool has_nonce = false;
    bool has_pid = false;

    for (int index = 1; index < argc; ++index) {
        const std::wstring_view argument(argv[index]);
        if (argument.starts_with(L"--pipe=")) {
            options.pipe_name.assign(argument.substr(7));
            has_pipe = options.pipe_name.starts_with(L"\\\\.\\pipe\\arcane-sdk-v2-") &&
                options.pipe_name.size() < 160;
        } else if (argument.starts_with(L"--config=")) {
            const std::wstring_view value = argument.substr(9);
            if (!value.empty() && value.size() < MAX_PATH) {
                options.config_path.assign(value);
            }
        } else if (argument.starts_with(L"--session=")) {
            has_nonce = decode_nonce(argument.substr(10), options.nonce);
        } else if (argument.starts_with(L"--game-pid=")) {
            has_pid = parse_pid(argument.substr(11), options.game_pid);
        }
    }

    if (!has_pipe || !has_nonce || !has_pid) {
        return std::nullopt;
    }
    return options;
}

} // namespace arcane::host
