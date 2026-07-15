#include "specialist_build_selector.hpp"

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include <arcane/contracts/client_contract.generated.hpp>

#include "feature_gate.hpp"
#include "hooking/relative_call.hpp"
#include "native_memory.hpp"
#include "native_ui_renderer.hpp"
#include "stock_widget_view.hpp"
#include "tnt_native_api.hpp"

namespace arcane::agent {
namespace {

extern "C" std::uintptr_t arcane_specialist_refresh_original = 0;
extern "C" std::uintptr_t arcane_specialist_draw_original = 0;
alignas(4) volatile LONG specialist_hook_state = 0;
alignas(4) volatile LONG specialist_draw_hook_state = 0;

struct specialist_refresh_bounds_state final {
    std::uintptr_t window = 0;
    stock_widget_border border{};
    bool valid = false;
};

specialist_refresh_bounds_state specialist_refresh_bounds{};
constexpr std::int32_t specialist_minimum_width = 220;
constexpr std::int32_t specialist_minimum_height = 260;
constexpr std::int32_t specialist_maximum_dimension = 1000;

constexpr std::uint32_t symbol_rva(std::string_view name) noexcept {
    for (const contracts::symbol_contract& symbol : contracts::symbols) {
        if (symbol.name == name) {
            return symbol.rva;
        }
    }
    return 0;
}

constexpr std::uint32_t refresh_call_rva = symbol_rva("SlInfoUpdateCallsite");
constexpr std::uint32_t refresh_original_rva = 0x00369D80U;
constexpr std::array<std::byte, 5> refresh_call_signature{
    std::byte{0xE8}, std::byte{0x35}, std::byte{0x7A}, std::byte{0x04}, std::byte{0x00}};
static_assert(refresh_call_rva == 0x00322346U);

[[nodiscard]] bool ensure_specialist_draw_hook(std::uintptr_t window) noexcept;

extern "C" void __cdecl arcane_capture_specialist_window(std::uintptr_t window) noexcept {
    if (feature_enabled(ipc::feature_id::specialist_build_sets)) {
        (void)ensure_specialist_draw_hook(window);
        ui_renderer().capture_specialist_window(window);
    }
}

extern "C" void __cdecl arcane_draw_specialist_window(std::uintptr_t window) noexcept {
    if (feature_enabled(ipc::feature_id::specialist_build_sets)) {
        ui_renderer().draw_specialist_window(window);
    }
}

extern "C" void __cdecl arcane_capture_specialist_refresh_bounds(
    std::uintptr_t window) noexcept {
    specialist_refresh_bounds = {};
    stock_widget_border border{};
    if (window == 0 || !stock_widget_view(window).live() ||
        !stock_widget_view(window).border(border) ||
        border.width() < specialist_minimum_width ||
        border.height() < specialist_minimum_height ||
        border.width() > specialist_maximum_dimension ||
        border.height() > specialist_maximum_dimension) {
        return;
    }
    specialist_refresh_bounds.window = window;
    specialist_refresh_bounds.border = border;
    specialist_refresh_bounds.valid = true;
}

extern "C" void __cdecl arcane_restore_specialist_refresh_bounds(
    std::uintptr_t window) noexcept {
    const specialist_refresh_bounds_state captured = specialist_refresh_bounds;
    specialist_refresh_bounds = {};
    if (!captured.valid || captured.window != window ||
        !stock_widget_view(window).live(true)) {
        return;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return;
    }
    (void)tnt_native::set_bounds(
        base,
        window,
        {
            captured.border.left,
            captured.border.top,
            captured.border.width(),
            captured.border.height(),
        });
}

extern "C" __declspec(naked) void arcane_specialist_refresh_probe() {
    __asm {
        push eax

        pushfd
        pushad
        mov eax, dword ptr [esp + 36]
        push eax
        call arcane_capture_specialist_refresh_bounds
        add esp, 4
        popad
        popfd

        call dword ptr [arcane_specialist_refresh_original]

        pushfd
        pushad
        mov eax, dword ptr [esp + 36]
        push eax
        call arcane_restore_specialist_refresh_bounds
        add esp, 4
        mov eax, dword ptr [esp + 36]
        push eax
        call arcane_capture_specialist_window
        add esp, 4
        popad
        popfd
        add esp, 4
        ret
    }
}

extern "C" __declspec(naked) void arcane_specialist_draw_probe() {
    __asm {
        push eax
        call dword ptr [arcane_specialist_draw_original]
        pop eax
        pushfd
        pushad
        push eax
        call arcane_draw_specialist_window
        add esp, 4
        popad
        popfd
        ret
    }
}

bool ensure_specialist_draw_hook(std::uintptr_t window) noexcept {
    if (window == 0 || !stock_widget_view(window).live()) {
        return false;
    }
    std::uintptr_t vtable = 0;
    std::uintptr_t current_draw = 0;
    if (!native_memory::read_pointer(window, vtable) ||
        !native_memory::read_pointer(vtable, current_draw)) {
        return false;
    }
    if (current_draw == reinterpret_cast<std::uintptr_t>(arcane_specialist_draw_probe)) {
        ::InterlockedExchange(&specialist_draw_hook_state, 2);
        return true;
    }

    const LONG current = ::InterlockedCompareExchange(&specialist_draw_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || current_draw < base || current_draw >= base + 0x00600000U ||
        !native_memory::has_access(current_draw, 1U, false, true)) {
        ::InterlockedExchange(&specialist_draw_hook_state, 0);
        return false;
    }

    auto* draw_slot = reinterpret_cast<std::uintptr_t*>(vtable);
    DWORD previous_protection = 0;
    if (::VirtualProtect(
            draw_slot,
            sizeof(*draw_slot),
            PAGE_EXECUTE_READWRITE,
            &previous_protection) == FALSE) {
        ::InterlockedExchange(&specialist_draw_hook_state, 0);
        return false;
    }
    arcane_specialist_draw_original = current_draw;
    *draw_slot = reinterpret_cast<std::uintptr_t>(arcane_specialist_draw_probe);
    ::FlushInstructionCache(::GetCurrentProcess(), draw_slot, sizeof(*draw_slot));
    DWORD ignored = 0;
    (void)::VirtualProtect(draw_slot, sizeof(*draw_slot), previous_protection, &ignored);
    ::InterlockedExchange(&specialist_draw_hook_state, 2);
    return true;
}

} // namespace

bool install_specialist_build_selector_hook() noexcept {
    const LONG current = ::InterlockedCompareExchange(&specialist_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || refresh_call_rva == 0) {
        ::InterlockedExchange(&specialist_hook_state, 0);
        return false;
    }

    hooking::relative_call_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(base + refresh_call_rva);
    specification.hook = arcane_specialist_refresh_probe;
    specification.expected_original = base + refresh_original_rva;
    specification.expected = refresh_call_signature;
    if (!hooking::install_relative_call(
            specification,
            arcane_specialist_refresh_original)) {
        ::InterlockedExchange(&specialist_hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&specialist_hook_state, 2);
    return true;
}

} // namespace arcane::agent
