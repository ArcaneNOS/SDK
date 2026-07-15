#pragma once

namespace arcane::agent {

[[nodiscard]] bool install_upgrade_booster_hook() noexcept;
void sync_upgrade_booster_ui() noexcept;
void reset_upgrade_booster() noexcept;
void notify_upgrade_booster_connection_closed() noexcept;

} // namespace arcane::agent
