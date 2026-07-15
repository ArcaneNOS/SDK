#pragma once

#include <Windows.h>

namespace arcane::agent {

[[nodiscard]] bool initialize_inventory_search() noexcept;
void sync_inventory_search_ui() noexcept;
[[nodiscard]] bool handle_inventory_search_message(const MSG& message) noexcept;
void reset_inventory_search() noexcept;

} // namespace arcane::agent
