#include "quickslot_mount_hooks.hpp"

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
std::uintptr_t arcane_quickslot_qset = 0;
std::uintptr_t arcane_quickslot_reject = 0;
std::uintptr_t arcane_quickslot_early_table = 0;
std::uintptr_t arcane_quickslot_early_default = 0;
std::uintptr_t arcane_quickslot_early_qset = 0;
std::uintptr_t arcane_quickslot_guard_continue = 0;
std::uintptr_t arcane_quickslot_guard_reject = 0;
}

alignas(4) volatile LONG quickslot_hook_state = 0;

constexpr std::uint32_t symbol_rva(std::string_view name) noexcept {
    for (const contracts::symbol_contract& symbol : contracts::symbols) {
        if (symbol.name == name) {
            return symbol.rva;
        }
    }
    return 0;
}

constexpr std::uint32_t drop_gate_rva = symbol_rva("QuickSlotMountInventoryDropGate");
constexpr std::uint32_t early_gate_rva = symbol_rva("QuickSlotMountInventoryEarlyDropGate");
constexpr std::uint32_t qset_guard_rva = symbol_rva("QuickSlotMountInventoryQsetItemGuard");
static_assert(drop_gate_rva == 0x003411A6U);
static_assert(early_gate_rva == 0x0034101EU);
static_assert(qset_guard_rva == 0x0032BD01U);

extern "C" int __cdecl arcane_quickslot_mount_feature_enabled() noexcept {
    return feature_enabled(ipc::feature_id::quickslot_mount) ? 1 : 0;
}

extern "C" __declspec(naked) void arcane_quickslot_drop_probe() {
    __asm {
        push eax
        push ecx
        push edx
        call arcane_quickslot_mount_feature_enabled
        test eax, eax
        pop edx
        pop ecx
        pop eax
        jz stock
        mov eax, dword ptr [ebp - 4]
        mov ax, word ptr [eax + 0x0B6]
        cmp ax, 0x9
        je qset
    stock:
        mov eax, dword ptr [ebp - 4]
        mov ax, word ptr [eax + 0x0B6]
        mov edx, eax
        dec edx
        sub dx, 0x2
        jnc reject
    qset:
        jmp dword ptr [arcane_quickslot_qset]
    reject:
        jmp dword ptr [arcane_quickslot_reject]
    }
}

extern "C" __declspec(naked) void arcane_quickslot_early_probe() {
    __asm {
        push eax
        push ecx
        push edx
        call arcane_quickslot_mount_feature_enabled
        test eax, eax
        pop edx
        pop ecx
        pop eax
        jz stock
        mov eax, dword ptr [ebp - 0x8]
        cmp byte ptr [eax + 0x0B4], 0x4
        jne stock
        mov eax, dword ptr [ebp - 0x4]
        cmp word ptr [eax + 0x0B6], 0x9
        je qset
    stock:
        mov eax, dword ptr [ebp - 0x4]
        mov al, byte ptr [eax + 0x0B4]
        and eax, 0x7F
        cmp eax, 0x27
        ja default_path
        jmp dword ptr [arcane_quickslot_early_table]
    default_path:
        jmp dword ptr [arcane_quickslot_early_default]
    qset:
        jmp dword ptr [arcane_quickslot_early_qset]
    }
}

extern "C" __declspec(naked) void arcane_quickslot_guard_probe() {
    __asm {
        push eax
        push ecx
        push edx
        call arcane_quickslot_mount_feature_enabled
        test eax, eax
        pop edx
        pop ecx
        pop eax
        jz stock
        // The two stock tests are repeated rather than shared with the path
        // below: esi is only known to be a live item once bl has cleared it, so
        // the mount test has to stay behind that check on both routes.
        test bl, bl
        jne allow
        cmp byte ptr [esi + 0x1C], 0
        je allow
        cmp word ptr [esi + 0x06], 0x9
        je allow
        jmp dword ptr [arcane_quickslot_guard_reject]
    stock:
        test bl, bl
        jne allow
        cmp byte ptr [esi + 0x1C], 0
        je allow
        jmp dword ptr [arcane_quickslot_guard_reject]
    allow:
        jmp dword ptr [arcane_quickslot_guard_continue]
    }
}

} // namespace

bool install_quickslot_mount_hooks() noexcept {
    const LONG current = ::InterlockedCompareExchange(&quickslot_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || drop_gate_rva == 0 || early_gate_rva == 0 || qset_guard_rva == 0) {
        ::InterlockedExchange(&quickslot_hook_state, 0);
        return false;
    }

    arcane_quickslot_qset = base + drop_gate_rva + 0x13;
    arcane_quickslot_reject = base + drop_gate_rva + 0x38;
    arcane_quickslot_early_table = base + early_gate_rva + 0x0C;
    arcane_quickslot_early_default = base + early_gate_rva + 0x5BA;
    arcane_quickslot_early_qset = base + early_gate_rva + 0x19B;
    arcane_quickslot_guard_continue = base + qset_guard_rva + 0x0E;
    arcane_quickslot_guard_reject = base + qset_guard_rva + 0x17A;

    std::array<hooking::inline_detour_spec, 3> specifications{};
    specifications[0].target = reinterpret_cast<std::byte*>(base + drop_gate_rva);
    specifications[0].hook = arcane_quickslot_drop_probe;
    specifications[0].expected = {
        std::byte{0x8B}, std::byte{0x45}, std::byte{0xFC}, std::byte{0x66},
        std::byte{0x8B}, std::byte{0x80}, std::byte{0xB6}, std::byte{0x00},
        std::byte{0x00}, std::byte{0x00}, std::byte{0x8B}, std::byte{0xD0},
        std::byte{0x4A}, std::byte{0x66}, std::byte{0x83}, std::byte{0xEA},
        std::byte{0x02}, std::byte{0x73}, std::byte{0x25}};
    specifications[0].overwrite_size = 19;

    specifications[1].target = reinterpret_cast<std::byte*>(base + early_gate_rva);
    specifications[1].hook = arcane_quickslot_early_probe;
    specifications[1].expected = {
        std::byte{0x83}, std::byte{0xE0}, std::byte{0x7F}, std::byte{0x83},
        std::byte{0xF8}, std::byte{0x27}, std::byte{0x0F}, std::byte{0x87},
        std::byte{0xAE}, std::byte{0x05}, std::byte{0x00}, std::byte{0x00}};
    specifications[1].overwrite_size = 12;

    specifications[2].target = reinterpret_cast<std::byte*>(base + qset_guard_rva);
    specifications[2].hook = arcane_quickslot_guard_probe;
    specifications[2].expected = {
        std::byte{0x84}, std::byte{0xDB}, std::byte{0x75}, std::byte{0x0A},
        std::byte{0x80}, std::byte{0x7E}, std::byte{0x1C}, std::byte{0x00},
        std::byte{0x0F}, std::byte{0x85}, std::byte{0x6C}, std::byte{0x01},
        std::byte{0x00}, std::byte{0x00}};
    specifications[2].overwrite_size = 14;

    std::array<hooking::installed_inline_detour, 3> installed{};
    if (!hooking::install_inline_detours(specifications, installed)) {
        ::InterlockedExchange(&quickslot_hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&quickslot_hook_state, 2);
    return true;
}

} // namespace arcane::agent
