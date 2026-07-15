#include "wing_override_hook.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

#include <arcane/contracts/wing_override_contract.hpp>

#include "feature_gate.hpp"
#include "hooking/inline_detour.hpp"

namespace arcane::agent {
namespace {

extern "C" {
std::uintptr_t arcane_wing_jump_table = 0;
std::uintptr_t arcane_wing_out_of_range = 0;
std::uintptr_t arcane_wing_success = 0;
std::uint32_t arcane_wing_style_max = contracts::wing_override::stock_style_max;
std::int32_t arcane_wing_override_result = std::numeric_limits<std::int32_t>::min();
}

alignas(4) volatile LONG wing_hook_state = 0;

extern "C" std::int32_t __cdecl arcane_resolve_additional_wing(
    std::int32_t style,
    std::int32_t level) noexcept {
    if (!feature_enabled(ipc::feature_id::wing_override)) {
        return std::numeric_limits<std::int32_t>::min();
    }
    return resolve_additional_wing(style, level);
}

extern "C" __declspec(naked) void arcane_wing_pre_resolve_hook() {
    __asm {
        pushad
        pushfd
        push ecx
        push eax
        call arcane_resolve_additional_wing
        add esp, 8
        mov dword ptr [arcane_wing_override_result], eax
        popfd
        popad

        cmp dword ptr [arcane_wing_override_result], 0x80000000
        je dispatch_stock
        mov edx, dword ptr [arcane_wing_override_result]
        mov dword ptr [ebx + 0x10], edx
        cmp edx, -1
        jne dispatch_success
        mov dword ptr [ebx + 0x0C], -1

    dispatch_success:
        jmp dword ptr [arcane_wing_success]

    dispatch_stock:
        mov edx, eax
        cmp edx, dword ptr [arcane_wing_style_max]
        ja dispatch_out_of_range
        mov eax, dword ptr [arcane_wing_jump_table]
        jmp dword ptr [eax + edx * 4]

    dispatch_out_of_range:
        jmp dword ptr [arcane_wing_out_of_range]
    }
}

} // namespace

bool install_wing_override_hook() noexcept {
    const LONG current = ::InterlockedCompareExchange(&wing_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        ::InterlockedExchange(&wing_hook_state, 0);
        return false;
    }
    arcane_wing_jump_table = base + contracts::wing_override::jump_table_rva;
    arcane_wing_out_of_range = base + contracts::wing_override::out_of_range_rva;
    arcane_wing_success = base + contracts::wing_override::success_rva;

    hooking::inline_detour_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(
        base + contracts::wing_override::pre_resolve_rva);
    specification.hook = arcane_wing_pre_resolve_hook;
    std::copy(
        contracts::wing_override::pre_resolve_signature.begin(),
        contracts::wing_override::pre_resolve_signature.end(),
        specification.expected.begin());
    specification.overwrite_size = contracts::wing_override::pre_resolve_signature.size();
    hooking::installed_inline_detour installed{};
    if (!hooking::install_inline_detours(
            std::span<const hooking::inline_detour_spec>(&specification, 1),
            std::span<hooking::installed_inline_detour>(&installed, 1))) {
        arcane_wing_jump_table = 0;
        arcane_wing_out_of_range = 0;
        arcane_wing_success = 0;
        ::InterlockedExchange(&wing_hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&wing_hook_state, 2);
    return true;
}

} // namespace arcane::agent
