#pragma once

#include <string>

#include "server_packet_features.hpp"

namespace arcane::host {

// Renders the description consumed by the stock battle-pass row. Templates
// are compiled into the host so login does not depend on a loose INI file.
[[nodiscard]] std::string render_battle_pass_description(
    const battle_pass_mission& mission);

} // namespace arcane::host
