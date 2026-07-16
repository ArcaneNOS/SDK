#pragma once

#include <Windows.h>

#include <string_view>

namespace arcane::agent {

void observe_map_drop_browser_packet(std::string_view packet) noexcept;
void sync_map_drop_browser_ui() noexcept;
[[nodiscard]] bool handle_map_drop_browser_message(const MSG& message) noexcept;
[[nodiscard]] bool close_map_drop_browser() noexcept;
void shutdown_map_drop_browser() noexcept;

} // namespace arcane::agent
