#include "sp_perfection_hooks.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include <arcane/contracts/sp_perfection_contract.hpp>
#include <arcane/ipc/protocol.hpp>

#include "feature_gate.hpp"
#include "hooking/inline_detour.hpp"

namespace arcane::agent {
namespace {

extern "C" {
std::uintptr_t arcane_sp_card_continue = 0;
std::uintptr_t arcane_sp_card_accept = 0;
std::uintptr_t arcane_sp_stone_continue = 0;
}

alignas(4) volatile LONG hook_state = 0;

extern "C" int __cdecl arcane_sp_perfection_enabled() noexcept {
    return feature_enabled(ipc::feature_id::sp_perfection_limited) ? 1 : 0;
}

extern "C" __declspec(naked) void arcane_sp_card_probe() {
    __asm {
        push eax
        push ecx
        push edx
        call arcane_sp_perfection_enabled
        test eax, eax
        pop edx
        pop ecx
        pop eax
        jz stock
        cmp edx, 0x7537
        jb stock
        cmp edx, 0x753E
        jbe accept
    stock:
        cmp edx, 0x1191
        jmp dword ptr [arcane_sp_card_continue]
    accept:
        jmp dword ptr [arcane_sp_card_accept]
    }
}

extern "C" __declspec(naked) void arcane_sp_stone_probe() {
    __asm {
        push ecx
        push edx
        call arcane_sp_perfection_enabled
        test eax, eax
        pop edx
        pop ecx
        jz stock
        cmp edx, 0x7537
        je ruby
        cmp edx, 0x7538
        je sapphire
        cmp edx, 0x7539
        je sapphire
        cmp edx, 0x753A
        je obsidian
        cmp edx, 0x753B
        je ruby
        cmp edx, 0x753C
        je topaz
        cmp edx, 0x753D
        je ruby
        cmp edx, 0x753E
        je sapphire
    stock:
        cmp edx, 0x392
        jmp dword ptr [arcane_sp_stone_continue]
    ruby:
        mov eax, 0x9D2
        ret
    sapphire:
        mov eax, 0x9D3
        ret
    obsidian:
        mov eax, 0x9D4
        ret
    topaz:
        mov eax, 0x9D5
        ret
    }
}

} // namespace

bool install_sp_perfection_hooks() noexcept {
    const LONG current = ::InterlockedCompareExchange(&hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        ::InterlockedExchange(&hook_state, 0);
        return false;
    }

    using namespace contracts::sp_perfection;
    arcane_sp_card_continue = base + limited_card_gate_rva + limited_card_gate_entry.size();
    arcane_sp_card_accept = base + limited_card_gate_rva + limited_card_accept_delta;
    arcane_sp_stone_continue = base + stone_resolver_rva + stone_resolver_entry.size();

    std::array<hooking::inline_detour_spec, 2> specifications{};
    specifications[0].target = reinterpret_cast<std::byte*>(base + limited_card_gate_rva);
    specifications[0].hook = arcane_sp_card_probe;
    std::copy(
        limited_card_gate_entry.begin(),
        limited_card_gate_entry.end(),
        specifications[0].expected.begin());
    specifications[0].overwrite_size = limited_card_gate_entry.size();

    specifications[1].target = reinterpret_cast<std::byte*>(base + stone_resolver_rva);
    specifications[1].hook = arcane_sp_stone_probe;
    std::copy(
        stone_resolver_entry.begin(),
        stone_resolver_entry.end(),
        specifications[1].expected.begin());
    specifications[1].overwrite_size = stone_resolver_entry.size();

    std::array<hooking::installed_inline_detour, 2> installed{};
    if (!hooking::install_inline_detours(specifications, installed)) {
        arcane_sp_card_continue = 0;
        arcane_sp_card_accept = 0;
        arcane_sp_stone_continue = 0;
        ::InterlockedExchange(&hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&hook_state, 2);
    return true;
}

} // namespace arcane::agent
