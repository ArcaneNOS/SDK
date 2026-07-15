#include "rank_icon_hooks.hpp"

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include <arcane/contracts/rank_icon_contract.hpp>

#include "hooking/inline_detour.hpp"
#include "rank_icon_renderer.hpp"

namespace arcane::agent {
namespace {

extern "C" {
std::uintptr_t arcane_rank_reputation_three_trampoline = 0;
std::uintptr_t arcane_rank_reputation_two_trampoline = 0;
std::uintptr_t arcane_rank_reputation_one_trampoline = 0;
std::uintptr_t arcane_rank_role_trampoline = 0;
}

alignas(4) volatile LONG rank_hook_state = 0;

extern "C" void __cdecl arcane_dispatch_rank_icon(
    std::uintptr_t layout,
    std::uintptr_t player,
    int role_renderer_fallback) noexcept {
    draw_rank_icon(layout, player, role_renderer_fallback != 0);
}

extern "C" __declspec(naked) void arcane_rank_reputation_three_probe() {
    __asm {
        pushad
        pushfd
        push 0
        push ebx
        push esi
        call arcane_dispatch_rank_icon
        add esp, 12
        popfd
        popad
        jmp dword ptr [arcane_rank_reputation_three_trampoline]
    }
}

extern "C" __declspec(naked) void arcane_rank_reputation_two_probe() {
    __asm {
        pushad
        pushfd
        push 0
        push ebx
        push esi
        call arcane_dispatch_rank_icon
        add esp, 12
        popfd
        popad
        jmp dword ptr [arcane_rank_reputation_two_trampoline]
    }
}

extern "C" __declspec(naked) void arcane_rank_reputation_one_probe() {
    __asm {
        pushad
        pushfd
        push 0
        push ebx
        push esi
        call arcane_dispatch_rank_icon
        add esp, 12
        popfd
        popad
        jmp dword ptr [arcane_rank_reputation_one_trampoline]
    }
}

extern "C" __declspec(naked) void arcane_rank_role_probe() {
    __asm {
        pushad
        pushfd
        push 1
        push ebx
        push esi
        call arcane_dispatch_rank_icon
        add esp, 12
        popfd
        popad
        jmp dword ptr [arcane_rank_role_trampoline]
    }
}

template <std::size_t Size>
void set_signature(
    hooking::inline_detour_spec& specification,
    const std::array<std::byte, Size>& signature) noexcept {
    for (std::size_t index = 0; index < signature.size(); ++index) {
        specification.expected[index] = signature[index];
    }
    specification.overwrite_size = signature.size();
}

} // namespace

bool install_rank_icon_hooks() noexcept {
    const LONG current = ::InterlockedCompareExchange(&rank_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        ::InterlockedExchange(&rank_hook_state, 0);
        return false;
    }

    std::array<hooking::inline_detour_spec, 4> specifications{};
    specifications[0].target = reinterpret_cast<std::byte*>(
        base + contracts::rank_icon::reputation_draw_three_rva);
    specifications[0].hook = arcane_rank_reputation_three_probe;
    specifications[0].trampoline_slot = &arcane_rank_reputation_three_trampoline;
    set_signature(specifications[0], contracts::rank_icon::reputation_draw_signature);

    specifications[1].target = reinterpret_cast<std::byte*>(
        base + contracts::rank_icon::reputation_draw_two_rva);
    specifications[1].hook = arcane_rank_reputation_two_probe;
    specifications[1].trampoline_slot = &arcane_rank_reputation_two_trampoline;
    set_signature(specifications[1], contracts::rank_icon::reputation_draw_signature);

    specifications[2].target = reinterpret_cast<std::byte*>(
        base + contracts::rank_icon::reputation_draw_one_rva);
    specifications[2].hook = arcane_rank_reputation_one_probe;
    specifications[2].trampoline_slot = &arcane_rank_reputation_one_trampoline;
    set_signature(specifications[2], contracts::rank_icon::reputation_draw_signature);

    specifications[3].target = reinterpret_cast<std::byte*>(
        base + contracts::rank_icon::role_draw_rva);
    specifications[3].hook = arcane_rank_role_probe;
    specifications[3].trampoline_slot = &arcane_rank_role_trampoline;
    set_signature(specifications[3], contracts::rank_icon::role_draw_signature);

    std::array<hooking::installed_inline_detour, 4> installed{};
    if (!hooking::install_inline_detours(specifications, installed)) {
        ::InterlockedExchange(&rank_hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&rank_hook_state, 2);
    return true;
}

} // namespace arcane::agent
