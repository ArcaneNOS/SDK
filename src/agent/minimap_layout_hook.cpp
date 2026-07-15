#include "minimap_layout_hook.hpp"

#include <Windows.h>

#include <cstdint>
#include <cstring>

#include <arcane/contracts/minimap_layout_contract.hpp>

#include "feature_gate.hpp"
#include "hooking/relative_call.hpp"
#include "native_memory.hpp"
#include "tnt_native_api.hpp"

namespace arcane::agent {
namespace {

extern "C" {
std::uintptr_t arcane_minimap_refresh_original = 0;
}

alignas(4) volatile LONG minimap_hook_state = 0;

extern "C" void __cdecl arcane_sync_minimap_layout(std::uintptr_t minimap) noexcept {
    if (!feature_enabled(ipc::feature_id::minimap_layout) || minimap == 0 ||
        !tnt_native::live_object(
            minimap,
            contracts::minimap::selector_count_offset + sizeof(std::int16_t),
            false)) {
        return;
    }

    std::uintptr_t map_image = 0;
    if (!native_memory::read_pointer(
            minimap + contracts::minimap::image_widget_offset,
            map_image)) {
        return;
    }

    std::int16_t selector_count = 0;
    __try {
        std::memcpy(
            &selector_count,
            reinterpret_cast<const void*>(
                minimap + contracts::minimap::selector_count_offset),
            sizeof(selector_count));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }

    const std::int32_t top = selector_count <= 1
        ? contracts::minimap::compact_top
        : contracts::minimap::stock_top;
    const ui::bounds desired{
        contracts::minimap::image_left,
        top,
        contracts::minimap::image_right - contracts::minimap::image_left,
        contracts::minimap::image_bottom - top};
    ui::bounds current{};
    if (tnt_native::read_bounds(map_image, current) &&
        current.x == desired.x && current.y == desired.y &&
        current.width == desired.width && current.height == desired.height) {
        return;
    }

    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    const bool updated = tnt_native::set_bounds(base, map_image, desired);
    (void)updated;
}

extern "C" __declspec(naked) void arcane_minimap_refresh_probe() {
    __asm {
        push eax
        call dword ptr [arcane_minimap_refresh_original]
        pushfd
        pushad
        mov eax, dword ptr [esp + 36]
        push eax
        call arcane_sync_minimap_layout
        add esp, 4
        popad
        popfd
        add esp, 4
        ret
    }
}

} // namespace

bool install_minimap_layout_hook() noexcept {
    const LONG current = ::InterlockedCompareExchange(&minimap_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }

    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || !tnt_native::verify_contract(base)) {
        ::InterlockedExchange(&minimap_hook_state, 0);
        return false;
    }

    hooking::relative_call_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(
        base + contracts::minimap::selector_refresh_call_rva);
    specification.hook = arcane_minimap_refresh_probe;
    specification.expected_original =
        base + contracts::minimap::selector_refresh_original_rva;
    specification.expected = contracts::minimap::selector_refresh_call_signature;
    if (!hooking::install_relative_call(
            specification,
            arcane_minimap_refresh_original)) {
        ::InterlockedExchange(&minimap_hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&minimap_hook_state, 2);
    return true;
}

} // namespace arcane::agent
