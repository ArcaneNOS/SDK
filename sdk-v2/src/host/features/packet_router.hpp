#pragma once

#include <string_view>

#include <arcane/ipc/protocol.hpp>

namespace arcane::host {

class packet_router final {
public:
    [[nodiscard]] ipc::feature_id route(std::string_view packet) const noexcept;
    [[nodiscard]] static std::string_view header(std::string_view packet) noexcept;
};

} // namespace arcane::host
