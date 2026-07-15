#pragma once

#include <cstdint>

#include <arcane/ipc/protocol.hpp>
#include <arcane/ui/components.hpp>

#include "pipe_server.hpp"

namespace arcane::host {

[[nodiscard]] bool send_ui_tree(
    pipe_server& pipe,
    std::uint64_t& sequence,
    ipc::feature_id feature,
    const ui::tree& tree) noexcept;

} // namespace arcane::host
