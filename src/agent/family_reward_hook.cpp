#include "family_reward_hook.hpp"

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include <arcane/contracts/client_contract.generated.hpp>

#include "feature_gate.hpp"
#include "hooking/inline_detour.hpp"

namespace arcane::agent {
namespace {

extern "C" {
std::uintptr_t arcane_family_reward_stock_trampoline = 0;
std::uintptr_t arcane_family_reward_continue = 0;
}

alignas(4) volatile LONG family_reward_hook_state = 0;

constexpr std::uint32_t symbol_rva(std::string_view name) noexcept {
    for (const contracts::symbol_contract& symbol : contracts::symbols) {
        if (symbol.name == name) {
            return symbol.rva;
        }
    }
    return 0;
}

constexpr std::uint32_t family_reward_rva =
    symbol_rva("FamilyRewardFxpActiveStateNormalize");
static_assert(family_reward_rva == 0x0024A547U);

extern "C" int __cdecl arcane_family_reward_feature_enabled() noexcept {
    return feature_enabled(ipc::feature_id::family_reward_fxp) ? 1 : 0;
}

extern "C" __declspec(naked) void arcane_family_reward_probe() {
    __asm {
        push eax
        push ecx
        push edx
        call arcane_family_reward_feature_enabled
        test eax, eax
        pop edx
        pop ecx
        pop eax
        jz stock
        cmp dword ptr [edi], 0x261D
        jne stock
        mov ax, 3
        sub ax, 1
        jmp dword ptr [arcane_family_reward_continue]

    stock:
        jmp dword ptr [arcane_family_reward_stock_trampoline]
    }
}

} // namespace

bool install_family_reward_hook() noexcept {
    const LONG current = ::InterlockedCompareExchange(&family_reward_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || family_reward_rva == 0) {
        ::InterlockedExchange(&family_reward_hook_state, 0);
        return false;
    }

    arcane_family_reward_continue = base + family_reward_rva + 8;
    hooking::inline_detour_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(base + family_reward_rva);
    specification.hook = arcane_family_reward_probe;
    specification.trampoline_slot = &arcane_family_reward_stock_trampoline;
    specification.expected = {
        std::byte{0x66}, std::byte{0x8B}, std::byte{0x47}, std::byte{0x04},
        std::byte{0x66}, std::byte{0x83}, std::byte{0xE8}, std::byte{0x01}};
    specification.overwrite_size = 8;

    hooking::installed_inline_detour installed{};
    if (!hooking::install_inline_detours(
            std::span<const hooking::inline_detour_spec>(&specification, 1),
            std::span<hooking::installed_inline_detour>(&installed, 1))) {
        arcane_family_reward_continue = 0;
        ::InterlockedExchange(&family_reward_hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&family_reward_hook_state, 2);
    return true;
}

} // namespace arcane::agent
