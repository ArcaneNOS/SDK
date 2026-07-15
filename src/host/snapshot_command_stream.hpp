#pragma once

#include <cstdint>
#include <span>

#include "features/server_packet_features.hpp"
#include "pipe_server.hpp"

namespace arcane::host {

[[nodiscard]] bool send_target_block_snapshot(
    pipe_server& pipe,
    std::uint64_t& sequence,
    std::uint64_t revision,
    std::span<const target_block> entries) noexcept;

[[nodiscard]] bool send_guard_talk_snapshot(
    pipe_server& pipe,
    std::uint64_t& sequence,
    std::uint64_t revision,
    std::span<const std::int32_t> entries) noexcept;

[[nodiscard]] bool send_rank_icon_snapshot(
    pipe_server& pipe,
    std::uint64_t& sequence,
    std::uint64_t revision,
    std::span<const rank_icon> entries) noexcept;

} // namespace arcane::host
