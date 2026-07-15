#include "wing_override_hook.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>

#include <arcane/contracts/wing_override_contract.hpp>

namespace arcane::agent {

std::int32_t resolve_additional_wing(
    std::int32_t style,
    std::int32_t level) noexcept {
    if (style != contracts::wing_override::blue_iced_onyx_style || level <= 0 ||
        static_cast<std::size_t>(level) >
            contracts::wing_override::blue_iced_onyx_by_level.size()) {
        return std::numeric_limits<std::int32_t>::min();
    }
    return contracts::wing_override::blue_iced_onyx_by_level[
        static_cast<std::size_t>(level - 1)];
}

} // namespace arcane::agent
