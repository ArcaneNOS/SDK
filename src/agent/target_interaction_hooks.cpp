#include "target_interaction_hooks.hpp"

#include <Windows.h>

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

#include <arcane/contracts/client_contract.generated.hpp>

#include "agent_runtime.hpp"
#include "hooking/inline_detour.hpp"
#include "state_snapshot.hpp"

namespace arcane::agent {
namespace {

extern "C" {
std::uintptr_t arcane_target_apply_trampoline = 0;
}

alignas(4) volatile LONG target_hook_state = 0;

constexpr std::uint32_t symbol_rva(std::string_view name) noexcept {
    for (const contracts::symbol_contract& symbol : contracts::symbols) {
        if (symbol.name == name) {
            return symbol.rva;
        }
    }
    return 0;
}

constexpr std::uint32_t target_filter_rva = symbol_rva("SpaceTargetCandidateFilter");
constexpr std::uint32_t target_apply_rva = symbol_rva("TargetApply");
static_assert(target_filter_rva == 0x0015F090U);
static_assert(target_apply_rva == 0x00171244U);

extern "C" int __cdecl arcane_target_entity_blocked(
    int visual_type,
    int entity_id) noexcept {
    return is_target_entity_blocked(visual_type, entity_id) ? 1 : 0;
}

extern "C" void __cdecl arcane_handle_target_apply_entity(const std::byte* entity) noexcept {
    if (entity == nullptr) {
        return;
    }

    std::int32_t entity_id = 0;
    std::uint8_t visual_type = 0;
    __try {
        visual_type = static_cast<std::uint8_t>(entity[4]);
        std::memcpy(&entity_id, entity + 8, sizeof(entity_id));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }

    // The client uses visual type 2 for monsters; the server wire packet uses type 3.
    if (visual_type != 2U || entity_id <= 0 || !is_guard_talkable(entity_id)) {
        return;
    }

    std::array<char, 48> packet{};
    constexpr std::string_view prefix = "npc_req 3 ";
    std::memcpy(packet.data(), prefix.data(), prefix.size());
    const auto converted = std::to_chars(
        packet.data() + prefix.size(), packet.data() + packet.size(), entity_id);
    if (converted.ec != std::errc{}) {
        return;
    }
    const std::size_t size = static_cast<std::size_t>(converted.ptr - packet.data());
    const bool queued = runtime().queue_packet(packet.data(), size);
    (void)queued;
}

// Exact stock function from Ghidra FUN_0055f090 plus the server block lookup.
extern "C" __declspec(naked) void arcane_space_target_candidate_filter_probe() {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        mov esi, eax
        mov eax, 1
        mov edx, dword ptr [ebp + 8]
        mov ecx, dword ptr [edx - 4]
        test ecx, ecx
        jl reject
        inc ecx
        mov edx, dword ptr [edx - 8]
        mov bl, byte ptr [esi + 4]

    scan:
        cmp bl, byte ptr [edx]
        je type_match
        inc edx
        dec ecx
        jnz scan

    reject:
        xor eax, eax
        jmp done

    type_match:
        mov eax, dword ptr [esi + 8]
        push eax
        movzx eax, bl
        push eax
        call arcane_target_entity_blocked
        add esp, 8
        test eax, eax
        jz accept
        xor eax, eax
        jmp done

    accept:
        mov eax, 1

    done:
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

// TargetApply receives the entity in EDX. The third stack boolean is the same guarded
// selection path used by the existing SDK; the stock prologue is replayed by the trampoline.
extern "C" __declspec(naked) void arcane_target_apply_probe() {
    __asm {
        push eax
        push ecx
        push edx
        cmp byte ptr [esp + 0x18], 0
        jz allow_target
        mov edx, dword ptr [esp]
        test edx, edx
        jz allow_target
        push edx
        call arcane_handle_target_apply_entity
        add esp, 4

    allow_target:
        pop edx
        pop ecx
        pop eax
        jmp dword ptr [arcane_target_apply_trampoline]
    }
}

} // namespace

bool install_target_interaction_hooks() noexcept {
    const LONG current = ::InterlockedCompareExchange(&target_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || target_filter_rva == 0 || target_apply_rva == 0) {
        ::InterlockedExchange(&target_hook_state, 0);
        return false;
    }

    std::array<hooking::inline_detour_spec, 2> specifications{};
    specifications[0].target = reinterpret_cast<std::byte*>(base + target_filter_rva);
    specifications[0].hook = arcane_space_target_candidate_filter_probe;
    specifications[0].expected = {
        std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC},
        std::byte{0x53}, std::byte{0x56}};
    specifications[0].overwrite_size = 5;

    specifications[1].target = reinterpret_cast<std::byte*>(base + target_apply_rva);
    specifications[1].hook = arcane_target_apply_probe;
    specifications[1].trampoline_slot = &arcane_target_apply_trampoline;
    specifications[1].expected = {
        std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC},
        std::byte{0x83}, std::byte{0xC4}, std::byte{0xB4}};
    specifications[1].overwrite_size = 6;

    std::array<hooking::installed_inline_detour, 2> installed{};
    if (!hooking::install_inline_detours(specifications, installed)) {
        ::InterlockedExchange(&target_hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&target_hook_state, 2);
    return true;
}

} // namespace arcane::agent
