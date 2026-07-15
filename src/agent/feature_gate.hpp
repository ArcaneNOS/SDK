#pragma once

#include <arcane/ipc/protocol.hpp>

namespace arcane::agent {

void reset_feature_gates() noexcept;
[[nodiscard]] bool block_feature(ipc::feature_id feature) noexcept;
[[nodiscard]] bool set_feature_enabled(ipc::feature_id feature, bool enabled) noexcept;
[[nodiscard]] bool feature_enabled(ipc::feature_id feature) noexcept;

} // namespace arcane::agent
