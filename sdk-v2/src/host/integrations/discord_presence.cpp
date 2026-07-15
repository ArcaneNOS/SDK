#include "discord_presence.hpp"

#include <Windows.h>

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace arcane::host::integrations {
namespace {

constexpr std::size_t maximum_payload_size = 1024;
constexpr std::uint32_t handshake_opcode = 0;
constexpr std::uint32_t frame_opcode = 1;

#pragma pack(push, 1)
struct discord_frame_header final {
    std::uint32_t opcode = 0;
    std::uint32_t length = 0;
};
#pragma pack(pop)

static_assert(sizeof(discord_frame_header) == 8);

[[nodiscard]] bool append(
    std::array<char, maximum_payload_size>& output,
    std::size_t& size,
    std::string_view value) noexcept {
    if (value.size() > output.size() - size) {
        return false;
    }
    std::memcpy(output.data() + size, value.data(), value.size());
    size += value.size();
    return true;
}

template <typename Integer>
[[nodiscard]] bool append_integer(
    std::array<char, maximum_payload_size>& output,
    std::size_t& size,
    Integer value) noexcept {
    const auto result = std::to_chars(output.data() + size, output.data() + output.size(), value);
    if (result.ec != std::errc{}) {
        return false;
    }
    size = static_cast<std::size_t>(result.ptr - output.data());
    return true;
}

[[nodiscard]] bool trusted_image_name(const wchar_t* path) noexcept {
    if (path == nullptr) {
        return false;
    }
    const wchar_t* name = path;
    for (const wchar_t* cursor = path; *cursor != L'\0'; ++cursor) {
        if (*cursor == L'\\' || *cursor == L'/') {
            name = cursor + 1;
        }
    }
    return ::_wcsicmp(name, L"Discord.exe") == 0 ||
        ::_wcsicmp(name, L"DiscordCanary.exe") == 0 ||
        ::_wcsicmp(name, L"DiscordPTB.exe") == 0;
}

} // namespace

discord_presence::~discord_presence() noexcept {
    stop();
}

bool discord_presence::start(
    std::uint64_t application_id,
    std::uint32_t game_pid) noexcept {
    stop();
    if (application_id == 0 || game_pid == 0 || !connect_pipe() ||
        !trusted_server() || !send_handshake(application_id) ||
        !send_activity(game_pid, false)) {
        pipe_.reset();
        game_pid_ = 0;
        return false;
    }
    game_pid_ = game_pid;
    return true;
}

void discord_presence::stop() noexcept {
    if (pipe_ && game_pid_ != 0) {
        const bool cleared = send_activity(game_pid_, true);
        (void)cleared;
    }
    pipe_.reset();
    game_pid_ = 0;
    nonce_ = 1;
}

bool discord_presence::connect_pipe() noexcept {
    for (unsigned index = 0; index < 10; ++index) {
        std::array<wchar_t, 64> path{};
        const int length = ::swprintf_s(
            path.data(), path.size(), L"\\\\.\\pipe\\discord-ipc-%u", index);
        if (length <= 0 || static_cast<std::size_t>(length) >= path.size()) {
            return false;
        }
        pipe_.reset(::CreateFileW(
            path.data(),
            GENERIC_READ | GENERIC_WRITE,
            0,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr));
        if (pipe_) {
            return true;
        }
    }
    return false;
}

bool discord_presence::trusted_server() const noexcept {
    if (!pipe_) {
        return false;
    }
    ULONG process_id = 0;
    if (::GetNamedPipeServerProcessId(pipe_.get(), &process_id) == FALSE || process_id == 0) {
        return false;
    }
    memory::unique_handle process(::OpenProcess(
        PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process_id));
    if (!process) {
        return false;
    }
    std::array<wchar_t, 1024> path{};
    DWORD size = static_cast<DWORD>(path.size());
    return ::QueryFullProcessImageNameW(process.get(), 0, path.data(), &size) != FALSE &&
        size != 0 && size < path.size() && trusted_image_name(path.data());
}

bool discord_presence::send_handshake(std::uint64_t application_id) noexcept {
    std::array<char, maximum_payload_size> payload{};
    std::size_t size = 0;
    return append(payload, size, "{\"v\":1,\"client_id\":\"") &&
        append_integer(payload, size, application_id) &&
        append(payload, size, "\"}") &&
        send_frame(handshake_opcode, std::string_view(payload.data(), size));
}

bool discord_presence::send_activity(std::uint32_t game_pid, bool clear) noexcept {
    std::array<char, maximum_payload_size> payload{};
    std::size_t size = 0;
    if (!append(payload, size, "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":") ||
        !append_integer(payload, size, game_pid) ||
        !append(payload, size, ",\"activity\":")) {
        return false;
    }
    if (clear) {
        if (!append(payload, size, "null")) {
            return false;
        }
    } else if (!append(
            payload,
            size,
            "{\"details\":\"Arcane\",\"state\":\"In game\"}")) {
        return false;
    }
    if (!append(payload, size, "},\"nonce\":\"") ||
        !append_integer(payload, size, nonce_++) ||
        !append(payload, size, "\"}")) {
        return false;
    }
    return send_frame(frame_opcode, std::string_view(payload.data(), size));
}

bool discord_presence::send_frame(
    std::uint32_t opcode,
    std::string_view payload) noexcept {
    if (!pipe_ || payload.empty() || payload.size() > maximum_payload_size) {
        return false;
    }
    std::array<std::byte, sizeof(discord_frame_header) + maximum_payload_size> frame{};
    const discord_frame_header header{
        opcode,
        static_cast<std::uint32_t>(payload.size()),
    };
    std::memcpy(frame.data(), &header, sizeof(header));
    std::memcpy(frame.data() + sizeof(header), payload.data(), payload.size());
    DWORD written = 0;
    const DWORD expected = static_cast<DWORD>(sizeof(header) + payload.size());
    return ::WriteFile(pipe_.get(), frame.data(), expected, &written, nullptr) != FALSE &&
        written == expected;
}

} // namespace arcane::host::integrations
