#include "role_name_hook.hpp"

#include <Windows.h>
#include <OleAuto.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

#include <arcane/contracts/role_name_contract.hpp>

#include "feature_gate.hpp"
#include "hooking/inline_detour.hpp"
#include "native_memory.hpp"
#include "role_display_catalog.hpp"

namespace arcane::agent {
namespace {

extern "C" {
std::uintptr_t arcane_role_name_trampoline = 0;
}

alignas(4) volatile LONG role_name_hook_state = 0;

extern "C" void __cdecl arcane_apply_role_name_override(
    std::uintptr_t frame,
    std::uintptr_t player) noexcept {
    if (frame < 0x10U || player == 0) {
        return;
    }

    // The stock entity renderer has already validated and dereferenced this
    // object. Keep the guarded read, but avoid VirtualQuery on every visible
    // entity and frame.
    std::uint8_t entity_type = 0;
    std::uint16_t raw_role = 0;
    __try {
        entity_type = *reinterpret_cast<const std::uint8_t*>(
            player + contracts::role_name::entity_type_offset);
        std::memcpy(
            &raw_role,
            reinterpret_cast<const void*>(player + contracts::role_name::player_role_offset),
            sizeof(raw_role));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    if (entity_type != contracts::role_name::player_entity_type) {
        return;
    }

    role_display_override display{};
    if (!resolve_role_display(raw_role, display) ||
        !feature_enabled(ipc::feature_id::role_name_color)) {
        return;
    }
    const std::uintptr_t color_slot = static_cast<std::uintptr_t>(
        static_cast<std::intptr_t>(frame) + contracts::role_name::draw_color_offset);
    if (native_memory::has_access(color_slot, sizeof(display.color), true)) {
        __try {
            *reinterpret_cast<std::uint32_t*>(color_slot) = display.color;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return;
        }
    }
    if (display.prefix.empty()) {
        return;
    }

    std::uintptr_t ansi_name = 0;
    if (!native_memory::read_pointer(
            player + contracts::role_name::player_name_offset,
            ansi_name) || ansi_name < sizeof(std::int32_t) ||
        !native_memory::has_access(ansi_name - sizeof(std::int32_t), sizeof(std::int32_t), false)) {
        return;
    }
    std::int32_t byte_length = 0;
    __try {
        std::memcpy(
            &byte_length,
            reinterpret_cast<const void*>(ansi_name - sizeof(byte_length)),
            sizeof(byte_length));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    if (byte_length <= 0 || byte_length > 512 ||
        !native_memory::has_access(ansi_name, static_cast<std::size_t>(byte_length), false)) {
        return;
    }

    std::array<wchar_t, 128> player_name{};
    const int wide_length = ::MultiByteToWideChar(
        CP_ACP,
        0,
        reinterpret_cast<const char*>(ansi_name),
        byte_length,
        player_name.data(),
        static_cast<int>(player_name.size()));
    if (wide_length <= 0 ||
        display.prefix.size() + static_cast<std::size_t>(wide_length) > 160U) {
        return;
    }

    std::array<wchar_t, 160> combined{};
    std::copy(display.prefix.begin(), display.prefix.end(), combined.begin());
    std::copy_n(
        player_name.begin(),
        wide_length,
        combined.begin() + static_cast<std::ptrdiff_t>(display.prefix.size()));
    const UINT combined_length = static_cast<UINT>(
        display.prefix.size() + static_cast<std::size_t>(wide_length));
    BSTR replacement = ::SysAllocStringLen(combined.data(), combined_length);
    if (replacement == nullptr) {
        return;
    }

    const std::uintptr_t text_address = static_cast<std::uintptr_t>(
        static_cast<std::intptr_t>(frame) + contracts::role_name::draw_text_offset);
    if (!native_memory::has_access(text_address, sizeof(BSTR), true)) {
        ::SysFreeString(replacement);
        return;
    }
    BSTR previous = nullptr;
    __try {
        auto* text_slot = reinterpret_cast<BSTR*>(text_address);
        previous = *text_slot;
        *text_slot = replacement;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ::SysFreeString(replacement);
        return;
    }
    if (previous != nullptr) {
        __try {
            ::SysFreeString(previous);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
}

extern "C" __declspec(naked) void arcane_role_name_probe() {
    __asm {
        pushfd
        pushad
        push ebx
        push ebp
        call arcane_apply_role_name_override
        add esp, 8
        popad
        popfd
        jmp dword ptr [arcane_role_name_trampoline]
    }
}

} // namespace

bool install_role_name_hook() noexcept {
    const LONG current = ::InterlockedCompareExchange(&role_name_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        ::InterlockedExchange(&role_name_hook_state, 0);
        return false;
    }

    hooking::inline_detour_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(
        base + contracts::role_name::draw_setup_rva);
    specification.hook = arcane_role_name_probe;
    specification.trampoline_slot = &arcane_role_name_trampoline;
    for (std::size_t index = 0; index < contracts::role_name::draw_setup_signature.size(); ++index) {
        specification.expected[index] = contracts::role_name::draw_setup_signature[index];
    }
    specification.overwrite_size = contracts::role_name::draw_setup_signature.size();

    hooking::installed_inline_detour installed{};
    if (!hooking::install_inline_detours(
            std::span<const hooking::inline_detour_spec>(&specification, 1),
            std::span<hooking::installed_inline_detour>(&installed, 1))) {
        ::InterlockedExchange(&role_name_hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&role_name_hook_state, 2);
    return true;
}

} // namespace arcane::agent
