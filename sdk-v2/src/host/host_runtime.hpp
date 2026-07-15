#pragma once

#include <Windows.h>

#include <array>
#include <cstdint>

#include <arcane/memory/unique_handle.hpp>

#include "command_line.hpp"
#include "feature_registry.hpp"
#include "host_configuration.hpp"
#include "integrations/discord_presence.hpp"
#include "pipe_server.hpp"

namespace arcane::host {

class host_runtime final {
public:
    host_runtime(host_options options, const host_configuration& configuration)
        : options_(std::move(options)),
          features_(configuration),
          discord_application_id_(configuration.discord_application_id()) {}
    host_runtime(const host_runtime&) = delete;
    host_runtime& operator=(const host_runtime&) = delete;

    [[nodiscard]] DWORD run() noexcept;

private:
    [[nodiscard]] bool accept_and_authenticate() noexcept;
    [[nodiscard]] bool validate_handshake(const ipc::handshake_payload& handshake) const noexcept;
    [[nodiscard]] bool game_is_alive() const noexcept;
    [[nodiscard]] bool publish_updated_views() noexcept;
    [[nodiscard]] bool publish_updated_snapshots() noexcept;
    [[nodiscard]] bool publish_feature_configuration() noexcept;

    host_options options_;
    memory::unique_handle game_process_;
    pipe_server pipe_;
    feature_registry features_;
    integrations::discord_presence discord_presence_;
    std::uint64_t discord_application_id_ = 0;
    std::uint64_t last_sequence_ = 0;
    std::uint64_t outgoing_sequence_ = 2;
    std::uint32_t dropped_agent_events_ = 0;
    std::array<std::uint32_t, feature_registry::feature_count + 1> ui_generations_{};
    std::uint64_t target_block_revision_ = 0;
    std::uint64_t guard_talk_revision_ = 0;
    std::uint64_t rank_icon_revision_ = 0;
};

} // namespace arcane::host
