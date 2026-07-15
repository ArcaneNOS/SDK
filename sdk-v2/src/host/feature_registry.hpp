#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <arcane/ipc/protocol.hpp>

#include "features/packet_router.hpp"
#include "features/feature_views.hpp"
#include "features/server_packet_features.hpp"
#include "host_configuration.hpp"
#include "native_state_store.hpp"

namespace arcane::host {

struct feature_status final {
    ipc::feature_id id{};
    std::string_view name;
    bool available = false;
    bool enabled = true;
    std::uint64_t event_count = 0;
};

class feature_registry final {
public:
    static constexpr std::size_t feature_count =
        static_cast<std::size_t>(ipc::feature_id::count) - 1;

    explicit feature_registry(const host_configuration& configuration = {}) noexcept;

    void dispatch(const ipc::event_payload& event) noexcept;
    void tick() noexcept;
    [[nodiscard]] bool build_command(
        const ipc::event_payload& event,
        ipc::command_payload& command) const noexcept;
    void shutdown() noexcept;
    [[nodiscard]] const feature_status* find(ipc::feature_id id) const noexcept;
    [[nodiscard]] const feature_views& views() const noexcept { return views_; }
    [[nodiscard]] const server_packet_features& packet_features() const noexcept {
        return packet_features_;
    }
    [[nodiscard]] const native_state_store& native_states() const noexcept {
        return native_states_;
    }

private:
    [[nodiscard]] feature_status* find_mutable(ipc::feature_id id) noexcept;

    std::array<feature_status, feature_count> features_{};
    packet_router packets_;
    server_packet_features packet_features_;
    native_state_store native_states_;
    feature_views views_;
};

} // namespace arcane::host
