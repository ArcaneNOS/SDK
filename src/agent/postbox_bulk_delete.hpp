#pragma once

#include <string_view>

namespace arcane::agent {

[[nodiscard]] bool initialize_postbox_bulk_delete() noexcept;
void observe_postbox_packet(std::string_view packet) noexcept;
void sync_postbox_bulk_delete_ui() noexcept;
void reset_postbox_bulk_delete() noexcept;
void notify_postbox_connection_closed() noexcept;

} // namespace arcane::agent
