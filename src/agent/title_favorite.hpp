#pragma once

namespace arcane::agent {

[[nodiscard]] bool install_title_favorite_hooks() noexcept;
void sync_title_favorite_ui() noexcept;
void reset_title_favorite() noexcept;
void notify_title_favorite_connection_closed() noexcept;

} // namespace arcane::agent
