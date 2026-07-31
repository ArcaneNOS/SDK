#include "packet_bridge_hook.hpp"

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

#include <arcane/contracts/client_contract.generated.hpp>
#include <arcane/ipc/protocol.hpp>

#include "agent_runtime.hpp"
#include "ancelloan_skill_bar.hpp"
#include "companion_skill_bar.hpp"
#include "hooking/inline_detour.hpp"
#include "map_drop_browser.hpp"
#include "postbox_bulk_delete.hpp"
#include "raid_loading_skip.hpp"

namespace arcane::agent {
namespace {

extern "C" {
std::uintptr_t arcane_packet_send_trampoline = 0;
std::uintptr_t arcane_packet_receive_trampoline = 0;
}

alignas(4) volatile LONG packet_hook_state = 0;

constexpr std::uint32_t symbol_rva(std::string_view name) noexcept {
    for (const contracts::symbol_contract& symbol : contracts::symbols) {
        if (symbol.name == name) {
            return symbol.rva;
        }
    }
    return 0;
}

constexpr std::uint32_t send_rva = symbol_rva("PacketSend");
constexpr std::uint32_t receive_rva = symbol_rva("PacketRecv");
static_assert(send_rva == 0x000EB078U);
static_assert(receive_rva == 0x000DB62CU);

[[nodiscard]] bool copy_delphi_packet(
    const char* source,
    std::array<char, ipc::max_payload_size>& destination,
    std::size_t& length) noexcept {
    length = 0;
    if (source == nullptr) {
        return false;
    }
    __try {
        const std::int32_t signed_length = *(reinterpret_cast<const std::int32_t*>(source) - 1);
        if (signed_length <= 0 || static_cast<std::size_t>(signed_length) > destination.size()) {
            return false;
        }
        length = static_cast<std::size_t>(signed_length);
        std::memcpy(destination.data(), source, length);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        length = 0;
        return false;
    }
}

extern "C" void __cdecl arcane_capture_packet_event(int sent, const char* packet) noexcept {
    std::array<char, ipc::max_payload_size> copy{};
    std::size_t length = 0;
    if (copy_delphi_packet(packet, copy, length)) {
        if (sent == 0) {
            observe_ancelloan_skill_bar_packet(
                std::string_view(copy.data(), length));
            observe_companion_skill_bar_packet(
                std::string_view(copy.data(), length));
            observe_map_drop_browser_packet(
                std::string_view(copy.data(), length));
            observe_postbox_packet(std::string_view(copy.data(), length));
            observe_raid_loading_packet(std::string_view(copy.data(), length));
        }
        const bool queued = runtime().emit_packet(sent != 0, copy.data(), length);
        (void)queued;
    }
}

extern "C" __declspec(naked) void arcane_packet_send_probe() {
    __asm {
        pushfd
        pushad
        push edx
        push 1
        call arcane_capture_packet_event
        add esp, 8
        popad
        popfd
        jmp dword ptr [arcane_packet_send_trampoline]
    }
}

extern "C" __declspec(naked) void arcane_packet_receive_probe() {
    __asm {
        pushfd
        pushad
        push edx
        push 0
        call arcane_capture_packet_event
        add esp, 8
        popad
        popfd
        jmp dword ptr [arcane_packet_receive_trampoline]
    }
}

} // namespace

bool install_packet_bridge_hooks() noexcept {
    const LONG current = ::InterlockedCompareExchange(&packet_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }

    const auto base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || send_rva == 0 || receive_rva == 0) {
        ::InterlockedExchange(&packet_hook_state, 0);
        return false;
    }

    std::array<hooking::inline_detour_spec, 2> specifications{};
    specifications[0].target = reinterpret_cast<std::byte*>(base + send_rva);
    specifications[0].hook = arcane_packet_send_probe;
    specifications[0].trampoline_slot = &arcane_packet_send_trampoline;
    specifications[0].expected = {
        std::byte{0x53}, std::byte{0x56}, std::byte{0x8B},
        std::byte{0xF2}, std::byte{0x8B}, std::byte{0xD8}};
    specifications[0].overwrite_size = 6;

    specifications[1].target = reinterpret_cast<std::byte*>(base + receive_rva);
    specifications[1].hook = arcane_packet_receive_probe;
    specifications[1].trampoline_slot = &arcane_packet_receive_trampoline;
    specifications[1].expected = {
        std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC},
        std::byte{0x83}, std::byte{0xC4}, std::byte{0xF0}};
    specifications[1].overwrite_size = 6;

    std::array<hooking::installed_inline_detour, 2> installed{};
    if (!hooking::install_inline_detours(specifications, installed)) {
        ::InterlockedExchange(&packet_hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&packet_hook_state, 2);
    return true;
}

std::uintptr_t original_packet_send_target() noexcept {
    if (::InterlockedCompareExchange(&packet_hook_state, 2, 2) != 2) {
        return 0;
    }
    return arcane_packet_send_trampoline;
}

std::uintptr_t installed_packet_send_target() noexcept {
    if (::InterlockedCompareExchange(&packet_hook_state, 2, 2) != 2 ||
        arcane_packet_send_trampoline == 0) {
        return 0;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    return base == 0 ? 0 : base + send_rva;
}

} // namespace arcane::agent
