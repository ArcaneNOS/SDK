#include "native_state_store.hpp"

#include <cmath>
#include <cstring>

namespace arcane::host {

bool native_state_store::dispatch(const ipc::event_payload& event) noexcept {
    if (event.type != ipc::event_type::state_sample || event.data_size > event.data.size()) {
        return false;
    }
    if (event.feature == ipc::feature_id::map_color &&
        event.data_size == sizeof(state::wire::map_color_sample)) {
        state::wire::map_color_sample sample{};
        std::memcpy(&sample, event.data.data(), sizeof(sample));
        if ((sample.flags & ~(state::wire::map_has_fog | state::wire::map_has_object)) != 0) {
            return false;
        }
        if ((sample.flags & state::wire::map_has_fog) != 0 &&
            (!std::isfinite(sample.fog_intensity[0]) ||
             !std::isfinite(sample.fog_intensity[1]))) {
            return false;
        }
        if ((sample.flags & state::wire::map_has_object) != 0) {
            for (float value : sample.object_rgb) {
                if (!std::isfinite(value)) return false;
            }
            for (float value : sample.object_rgb_delta) {
                if (!std::isfinite(value)) return false;
            }
        }
        map_color_.sample = sample;
        ++map_color_.revision;
        return true;
    }
    if (event.feature == ipc::feature_id::connection_state &&
        event.data_size == sizeof(state::wire::connection_channel_sample)) {
        state::wire::connection_channel_sample sample{};
        std::memcpy(&sample, event.data.data(), sizeof(sample));
        if ((sample.flags & ~state::wire::connection_has_channel) != 0 ||
            sample.server > 255 || sample.channel > 255) {
            return false;
        }
        connection_channel_.sample = sample;
        ++connection_channel_.revision;
        return true;
    }
    if (event.feature == ipc::feature_id::character_customization &&
        event.data_size == sizeof(state::wire::player_character_sample)) {
        state::wire::player_character_sample sample{};
        std::memcpy(&sample, event.data.data(), sizeof(sample));
        if ((sample.flags & ~state::wire::player_has_character) != 0 ||
            (((sample.flags & state::wire::player_has_character) != 0) !=
             (sample.character_id > 0))) {
            return false;
        }
        player_character_.sample = sample;
        ++player_character_.revision;
        return true;
    }
    return false;
}

void native_state_store::clear() noexcept {
    const std::uint64_t map_revision = map_color_.revision + 1;
    const std::uint64_t connection_revision = connection_channel_.revision + 1;
    const std::uint64_t player_revision = player_character_.revision + 1;
    map_color_ = {};
    connection_channel_ = {};
    player_character_ = {};
    map_color_.revision = map_revision;
    connection_channel_.revision = connection_revision;
    player_character_.revision = player_revision;
}

} // namespace arcane::host
