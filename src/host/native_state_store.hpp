#pragma once

#include <cstdint>

#include <arcane/ipc/protocol.hpp>
#include <arcane/state/native_state_wire.hpp>

namespace arcane::host {

struct map_color_state final {
    state::wire::map_color_sample sample{};
    std::uint64_t revision = 0;
};

struct connection_channel_state final {
    state::wire::connection_channel_sample sample{};
    std::uint64_t revision = 0;
};

struct player_character_state final {
    state::wire::player_character_sample sample{};
    std::uint64_t revision = 0;
};

class native_state_store final {
public:
    [[nodiscard]] bool dispatch(const ipc::event_payload& event) noexcept;
    void clear() noexcept;

    [[nodiscard]] const map_color_state& map_color() const noexcept { return map_color_; }
    [[nodiscard]] const connection_channel_state& connection_channel() const noexcept {
        return connection_channel_;
    }
    [[nodiscard]] const player_character_state& player_character() const noexcept {
        return player_character_;
    }

private:
    map_color_state map_color_{};
    connection_channel_state connection_channel_{};
    player_character_state player_character_{};
};

} // namespace arcane::host
