#pragma once

namespace arcane::agent {

// UI-thread-only, bounded reconciliation of the stock Ancelloan skill-bar tree.
void sync_ancelloan_skill_bar() noexcept;

} // namespace arcane::agent
