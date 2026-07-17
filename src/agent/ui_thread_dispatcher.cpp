#include "ui_thread_dispatcher.hpp"

#include <cstdint>

#include "ancelloan_skill_bar.hpp"
#include "agent_runtime.hpp"
#include "companion_skill_bar.hpp"
#include "inventory_search.hpp"
#include "map_drop_browser.hpp"
#include "motion_emotes.hpp"
#include "native_ui_renderer.hpp"
#include "postbox_bulk_delete.hpp"
#include "standard_info.hpp"
#include "static_feature_patches.hpp"
#include "title_favorite.hpp"
#include "upgrade_booster.hpp"

namespace arcane::agent {
namespace {

alignas(4) volatile LONG dispatcher_state = 0;
HHOOK message_hook = nullptr;
DWORD ui_thread_id = 0;
ULONGLONG next_stock_widget_reconcile = 0;

BOOL CALLBACK find_main_window(HWND window, LPARAM parameter) noexcept {
    DWORD process_id = 0;
    const DWORD thread_id = ::GetWindowThreadProcessId(window, &process_id);
    if (thread_id == 0 || process_id != ::GetCurrentProcessId() ||
        ::GetWindow(window, GW_OWNER) != nullptr || !::IsWindowVisible(window)) {
        return TRUE;
    }
    *reinterpret_cast<DWORD*>(parameter) = thread_id;
    return FALSE;
}

LRESULT CALLBACK message_filter(int code, WPARAM parameter, LPARAM message_pointer) noexcept {
    if (code >= 0 && message_pointer != 0 && ::GetCurrentThreadId() == ui_thread_id) {
        runtime().pump_ui_commands();
        ui_renderer().reconcile_animations();
        sync_ancelloan_skill_bar();
        const ULONGLONG now = ::GetTickCount64();
        if (now >= next_stock_widget_reconcile) {
            ui_renderer().reconcile_specialist_build_selector();
            sync_companion_skill_bar();
            reconcile_static_feature_patches();
            sync_standard_info_ui();
            sync_title_favorite_ui();
            sync_upgrade_booster_ui();
            sync_postbox_bulk_delete_ui();
            sync_inventory_search_ui();
            sync_map_drop_browser_ui();
            ui_renderer().reconcile_hud_visibility();
            next_stock_widget_reconcile = now + 100U;
        }
        auto* message = reinterpret_cast<MSG*>(message_pointer);
        const bool map_drop_input = parameter == PM_REMOVE &&
            handle_map_drop_browser_message(*message);
        const bool inventory_search_input = parameter == PM_REMOVE &&
            handle_inventory_search_message(*message);
        const bool community_reward_mouse = parameter == PM_REMOVE &&
            ui_renderer().handle_community_reward_message(*message);
        const bool escape_closed_overlay = !map_drop_input && !inventory_search_input &&
            parameter == PM_REMOVE &&
            (message->message == WM_KEYDOWN || message->message == WM_SYSKEYDOWN) &&
            message->wParam == VK_ESCAPE && ui_renderer().close_topmost_window();
        if (map_drop_input || inventory_search_input || community_reward_mouse || escape_closed_overlay ||
            handle_motion_emote_message(*message)) {
            message->message = WM_NULL;
            message->wParam = 0;
            message->lParam = 0;
        }
    }
    return ::CallNextHookEx(message_hook, code, parameter, message_pointer);
}

} // namespace

bool install_ui_thread_dispatcher(HMODULE module) noexcept {
    const LONG current = ::InterlockedCompareExchange(&dispatcher_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }

    DWORD discovered_thread = 0;
    if (module == nullptr ||
        ::EnumWindows(find_main_window, reinterpret_cast<LPARAM>(&discovered_thread)) == FALSE &&
            discovered_thread == 0) {
        ::InterlockedExchange(&dispatcher_state, 0);
        return false;
    }
    if (discovered_thread == 0) {
        ::InterlockedExchange(&dispatcher_state, 0);
        return false;
    }

    ui_thread_id = discovered_thread;
    next_stock_widget_reconcile = 0;
    message_hook = ::SetWindowsHookExW(WH_GETMESSAGE, message_filter, module, ui_thread_id);
    if (message_hook == nullptr) {
        ui_thread_id = 0;
        ::InterlockedExchange(&dispatcher_state, 0);
        return false;
    }
    ::InterlockedExchange(&dispatcher_state, 2);
    return true;
}

void wake_ui_thread_dispatcher() noexcept {
    if (::InterlockedCompareExchange(&dispatcher_state, 0, 0) == 2 && ui_thread_id != 0) {
        (void)::PostThreadMessageW(ui_thread_id, WM_NULL, 0, 0);
    }
}

void uninstall_ui_thread_dispatcher() noexcept {
    const LONG previous = ::InterlockedExchange(&dispatcher_state, 3);
    if (previous == 2 && message_hook != nullptr) {
        (void)::UnhookWindowsHookEx(message_hook);
    }
    message_hook = nullptr;
    ui_thread_id = 0;
    next_stock_widget_reconcile = 0;
    shutdown_map_drop_browser();
    ::InterlockedExchange(&dispatcher_state, 0);
}

} // namespace arcane::agent
