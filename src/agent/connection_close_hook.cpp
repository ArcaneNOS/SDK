#include "connection_close_hook.hpp"

#include <Windows.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include <arcane/contracts/client_contract.generated.hpp>

#include "agent_runtime.hpp"
#include "hooking/inline_detour.hpp"
#include "postbox_bulk_delete.hpp"
#include "title_favorite.hpp"
#include "transport/transport_runtime.hpp"
#include "upgrade_booster.hpp"

namespace arcane::agent {
namespace {

extern "C" std::uintptr_t arcane_connection_close_continue = 0;
alignas(4) volatile LONG connection_close_hook_state = 0;

constexpr std::uint32_t symbol_rva(std::string_view name) noexcept {
    for (const contracts::symbol_contract& symbol : contracts::symbols) {
        if (symbol.name == name) {
            return symbol.rva;
        }
    }
    return 0;
}

constexpr std::uint32_t close_rva = symbol_rva("WinsockClose");
static_assert(close_rva == 0x000DAD10U);

extern "C" void __cdecl arcane_notify_connection_closed() noexcept {
    transport::reset_transport_crypto_sessions();
    notify_title_favorite_connection_closed();
    notify_upgrade_booster_connection_closed();
    notify_postbox_connection_closed();
    const bool queued = runtime().emit_lifecycle(ipc::lifecycle_event::connection_closed);
    (void)queued;
}

extern "C" __declspec(naked) void arcane_connection_close_probe() {
    __asm {
        pushad
        pushfd
        call arcane_notify_connection_closed
        popfd
        popad
        push ebx
        mov ebx, eax
        mov byte ptr [ebx + 0x4334], 0
        jmp dword ptr [arcane_connection_close_continue]
    }
}

} // namespace

bool install_connection_close_hook() noexcept {
    const LONG current = ::InterlockedCompareExchange(&connection_close_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || close_rva == 0) {
        ::InterlockedExchange(&connection_close_hook_state, 0);
        return false;
    }

    arcane_connection_close_continue = base + close_rva + 10;
    hooking::inline_detour_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(base + close_rva);
    specification.hook = arcane_connection_close_probe;
    specification.expected = {
        std::byte{0x53}, std::byte{0x8B}, std::byte{0xD8}, std::byte{0xC6},
        std::byte{0x83}, std::byte{0x34}, std::byte{0x43}, std::byte{0x00},
        std::byte{0x00}, std::byte{0x00}};
    specification.overwrite_size = 10;
    hooking::installed_inline_detour installed{};
    if (!hooking::install_inline_detours(
            std::span<const hooking::inline_detour_spec>(&specification, 1),
            std::span<hooking::installed_inline_detour>(&installed, 1))) {
        arcane_connection_close_continue = 0;
        ::InterlockedExchange(&connection_close_hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&connection_close_hook_state, 2);
    return true;
}

} // namespace arcane::agent
