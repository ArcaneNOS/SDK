#pragma once

#include <string_view>

namespace arcane::agent {

// Packet-hook notification for stock map/skill-bar rebuilds. This only arms a
// short UI-thread settle window; it never touches widgets from the packet hook.
void observe_ancelloan_skill_bar_packet(std::string_view packet) noexcept;

// UI-thread-only, bounded reconciliation of the stock Ancelloan skill-bar tree.
void sync_ancelloan_skill_bar() noexcept;

} // namespace arcane::agent
