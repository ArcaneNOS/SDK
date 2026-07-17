#pragma once

#include <Windows.h>

namespace arcane::agent {
[[nodiscard]] constexpr bool inventory_search_message_requires_widget_lookup(
    UINT message,
    bool owns_keyboard_focus) noexcept {
    if (message == WM_LBUTTONDOWN) {
        return true;
    }
    if (!owns_keyboard_focus) {
        return false;
    }
    switch (message) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYUP:
    case WM_CHAR:
    case WM_SYSCHAR:
        return true;
    default:
        return false;
    }
}


[[nodiscard]] bool initialize_inventory_search() noexcept;
void sync_inventory_search_ui() noexcept;
[[nodiscard]] bool handle_inventory_search_message(const MSG& message) noexcept;
void reset_inventory_search() noexcept;

} // namespace arcane::agent
