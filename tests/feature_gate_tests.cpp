#include <iostream>

#include "feature_gate.hpp"

int main() {
    using arcane::ipc::feature_id;

    arcane::agent::reset_feature_gates();
    if (arcane::agent::feature_enabled(feature_id::quickslot_mount) ||
        arcane::agent::feature_enabled(feature_id::family_reward_fxp)) {
        return 1;
    }
    if (!arcane::agent::set_feature_enabled(feature_id::quickslot_mount, true) ||
        !arcane::agent::set_feature_enabled(feature_id::family_reward_fxp, true) ||
        !arcane::agent::feature_enabled(feature_id::quickslot_mount) ||
        !arcane::agent::feature_enabled(feature_id::family_reward_fxp)) {
        return 1;
    }
    if (!arcane::agent::set_feature_enabled(feature_id::quickslot_mount, false) ||
        arcane::agent::feature_enabled(feature_id::quickslot_mount) ||
        !arcane::agent::feature_enabled(feature_id::family_reward_fxp)) {
        return 1;
    }
    if (arcane::agent::set_feature_enabled(feature_id{}, true) ||
        arcane::agent::set_feature_enabled(feature_id::count, true)) {
        return 1;
    }
    if (!arcane::agent::block_feature(feature_id::family_reward_fxp) ||
        arcane::agent::set_feature_enabled(feature_id::family_reward_fxp, true) ||
        arcane::agent::feature_enabled(feature_id::family_reward_fxp)) {
        return 1;
    }
    arcane::agent::reset_feature_gates();
    if (arcane::agent::feature_enabled(feature_id::family_reward_fxp) ||
        !arcane::agent::set_feature_enabled(feature_id::family_reward_fxp, true) ||
        !arcane::agent::feature_enabled(feature_id::family_reward_fxp)) {
        return 1;
    }
    std::cout << "FOCUSED_FEATURE_GATES=PASS\n";
    return 0;
}
