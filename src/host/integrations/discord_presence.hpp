#pragma once

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include <arcane/memory/unique_handle.hpp>

namespace arcane::host::integrations {

class discord_presence final {
public:
    discord_presence() noexcept = default;
    discord_presence(const discord_presence&) = delete;
    discord_presence& operator=(const discord_presence&) = delete;
    ~discord_presence() noexcept;

    [[nodiscard]] bool start(
        std::uint64_t application_id,
        std::uint32_t game_pid) noexcept;
    void stop() noexcept;
    [[nodiscard]] bool connected() const noexcept { return static_cast<bool>(pipe_); }

private:
    [[nodiscard]] bool connect_pipe() noexcept;
    [[nodiscard]] bool trusted_server() const noexcept;
    [[nodiscard]] bool send_handshake(std::uint64_t application_id) noexcept;
    [[nodiscard]] bool send_activity(std::uint32_t game_pid, bool clear) noexcept;
    [[nodiscard]] bool send_frame(
        std::uint32_t opcode,
        std::string_view payload) noexcept;

    memory::unique_handle pipe_{};
    std::uint64_t nonce_ = 1;
    std::uint32_t game_pid_ = 0;
};

} // namespace arcane::host::integrations
