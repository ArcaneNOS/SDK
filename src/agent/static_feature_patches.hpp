#pragma once

#include <arcane/ipc/protocol.hpp>

namespace arcane::agent {

[[nodiscard]] bool update_static_feature_patch(
    ipc::feature_id feature,
    bool enabled) noexcept;
void reset_static_feature_patches() noexcept;
void reconcile_static_feature_patches() noexcept;

} // namespace arcane::agent
