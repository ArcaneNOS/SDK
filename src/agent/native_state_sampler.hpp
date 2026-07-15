#pragma once

#include <arcane/state/native_state_wire.hpp>

namespace arcane::agent {

class agent_runtime;

class native_state_sampler final {
public:
    void reset() noexcept;
    void sample(agent_runtime& runtime) noexcept;

private:
    state::wire::map_color_sample last_map_{};
    state::wire::connection_channel_sample last_connection_{};
    state::wire::player_character_sample last_player_{};
    bool map_published_ = false;
    bool connection_published_ = false;
    bool player_published_ = false;
};

// Exact, guarded player identity query for UI-thread actions such as motion
// packets. Returns zero outside the world or when the client contract fails.
[[nodiscard]] std::int32_t current_player_character_id() noexcept;

} // namespace arcane::agent
