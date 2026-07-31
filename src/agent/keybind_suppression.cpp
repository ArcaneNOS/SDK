#include "keybind_suppression.hpp"

#include <Windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

#include <arcane/contracts/client_contract.generated.hpp>

#include "hooking/inline_detour.hpp"

namespace arcane::agent {
namespace {

extern "C" std::uintptr_t arcane_keybind_continue = 0;
extern "C" std::uintptr_t arcane_keybind_dispatch = 0;
alignas(4) volatile LONG keybind_suppression_state = 0;

constexpr std::uint32_t symbol_rva(std::string_view name) noexcept {
    for (const contracts::symbol_contract& symbol : contracts::symbols) {
        if (symbol.name == name) {
            return symbol.rva;
        }
    }
    return 0;
}

// The single instruction that dispatches a key action. Reached from the
// client's KeyDown with eax = the handler, edx = the key record whose first
// word is the virtual key, and ecx = the Delphi shift state (ssShift 1,
// ssAlt 2, ssCtrl 4). The modifier never reaches the key word, so the pair has
// to be tested here rather than matched against a packed shortcut -- the client
// has no shortcut table to edit, and it masks keys with a per-call cookie.
constexpr std::uint32_t keybind_rva = symbol_rva("KeyBind");
static_assert(keybind_rva == 0x0037D210U);

constexpr std::size_t dispatch_call_size = 5;

// Macros rather than constants: MSVC substitutes a C++ constant into __asm as a
// memory reference, so `cmp word ptr [edx], <constexpr>` fails to assemble and
// `test cl, <constexpr>` silently reads memory instead of testing a bit. The
// assembler has to see the literal.
#define ARCANE_VIRTUAL_KEY_RETURN 0x0D
#define ARCANE_SHIFT_STATE_SHIFT 0x01

extern "C" __declspec(naked) void arcane_keybind_probe() {
    __asm {
        test cl, ARCANE_SHIFT_STATE_SHIFT
        jz pass
        cmp word ptr [edx], ARCANE_VIRTUAL_KEY_RETURN
        jne pass
        // Shift+Enter: return without dispatching. Plain Enter still carries
        // chat, because it arrives with the shift bit clear.
        jmp dword ptr [arcane_keybind_continue]
    pass:
        call dword ptr [arcane_keybind_dispatch]
        jmp dword ptr [arcane_keybind_continue]
    }
}

#undef ARCANE_VIRTUAL_KEY_RETURN
#undef ARCANE_SHIFT_STATE_SHIFT

} // namespace

bool install_keybind_suppression_hook() noexcept {
    const LONG current = ::InterlockedCompareExchange(&keybind_suppression_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || keybind_rva == 0) {
        ::InterlockedExchange(&keybind_suppression_state, 0);
        return false;
    }

    const std::uintptr_t site = base + keybind_rva;
    // The replaced instruction is the only route to the dispatcher, so its
    // target is recovered from that call's own displacement rather than pinned
    // as a second contract symbol: one address to keep correct instead of two.
    std::int32_t displacement = 0;
    std::memcpy(&displacement, reinterpret_cast<const void*>(site + 1), sizeof(displacement));
    arcane_keybind_dispatch =
        site + dispatch_call_size + static_cast<std::uintptr_t>(displacement);
    arcane_keybind_continue = site + dispatch_call_size;

    hooking::inline_detour_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(site);
    specification.hook = arcane_keybind_probe;
    // Verified against the supported client; installation fails closed if the
    // dispatch call is not byte for byte what the contract was built from.
    specification.expected = {
        std::byte{0xE8}, std::byte{0x9B}, std::byte{0xC3}, std::byte{0xDD},
        std::byte{0xFF}};
    specification.overwrite_size = dispatch_call_size;
    hooking::installed_inline_detour installed{};
    if (!hooking::install_inline_detours(
            std::span<const hooking::inline_detour_spec>(&specification, 1),
            std::span<hooking::installed_inline_detour>(&installed, 1))) {
        arcane_keybind_dispatch = 0;
        arcane_keybind_continue = 0;
        ::InterlockedExchange(&keybind_suppression_state, 0);
        return false;
    }
    ::InterlockedExchange(&keybind_suppression_state, 2);
    return true;
}

} // namespace arcane::agent
