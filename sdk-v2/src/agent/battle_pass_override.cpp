#include "battle_pass_override.hpp"

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>

#include <arcane/contracts/battle_pass_contract.hpp>
#include <arcane/contracts/tnt_native_contract.hpp>
#include <arcane/ipc/protocol.hpp>

#include "feature_gate.hpp"
#include "hooking/inline_detour.hpp"
#include "native_memory.hpp"

namespace arcane::agent {
namespace {

using namespace contracts::battle_pass;

struct override_entry final {
    std::int16_t select_id = 0;
    std::array<char, ui::wire::text_capacity> text{};
    bool valid = false;
};

SRWLOCK override_lock = SRWLOCK_INIT;
std::array<override_entry, override_catalog_capacity> overrides{};
alignas(4) volatile LONG hook_state = 0;

extern "C" {
std::uintptr_t arcane_battle_pass_loop_continue = 0;
std::uintptr_t arcane_battle_pass_loop_exit = 0;
}

[[nodiscard]] bool copy_override(
    std::int16_t select_id,
    std::array<char, ui::wire::text_capacity>& output) noexcept {
    output = {};
    ::AcquireSRWLockShared(&override_lock);
    bool found = false;
    for (const override_entry& entry : overrides) {
        if (entry.valid && entry.select_id == select_id) {
            output = entry.text;
            found = true;
            break;
        }
    }
    ::ReleaseSRWLockShared(&override_lock);
    return found;
}

[[nodiscard]] bool assign_text(
    std::uintptr_t destination,
    const std::array<char, ui::wire::text_capacity>& text) noexcept {
    const std::size_t length = ::strnlen_s(text.data(), text.size());
    if (length == 0 || length >= text.size() ||
        length > std::numeric_limits<std::uint32_t>::max() ||
        !native_memory::has_access(destination, sizeof(std::uintptr_t), true)) {
        return false;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return false;
    }
    const std::uintptr_t function = base + contracts::tnt::wide_from_pchar_len_rva;
    const char* source = text.data();
    const std::uint32_t byte_count = static_cast<std::uint32_t>(length);
    __try {
        __asm {
            mov eax, destination
            mov edx, source
            mov ecx, byte_count
            call function
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

extern "C" void __cdecl arcane_apply_battle_pass_override(
    std::uintptr_t widget,
    std::uintptr_t row,
    std::uintptr_t row_index) noexcept {
    if (!feature_enabled(ipc::feature_id::battle_pass) ||
        row_index >= visible_row_count ||
        !native_memory::has_access(row, native_row_size, false) ||
        !native_memory::has_access(
            widget,
            progress_labels_offset + visible_row_count * sizeof(std::uintptr_t),
            false)) {
        return;
    }

    std::int16_t select_id = 0;
    __try {
        std::memcpy(&select_id, reinterpret_cast<const void*>(row), sizeof(select_id));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    std::array<char, ui::wire::text_capacity> text{};
    if (!copy_override(select_id, text)) {
        return;
    }

    std::uintptr_t label = 0;
    if (!native_memory::read_pointer(
            widget + description_labels_offset +
                row_index * sizeof(std::uintptr_t),
            label) ||
        label == 0) {
        return;
    }
    (void)assign_text(label + label_text_offset, text);
}

extern "C" __declspec(naked) void arcane_battle_pass_row_probe() {
    __asm {
        pushfd
        pushad
        push ebx
        push edi
        push esi
        call arcane_apply_battle_pass_override
        add esp, 12
        popad
        popfd

        inc ebx
        cmp ebx, 9
        jne continue_loop
        jmp dword ptr [arcane_battle_pass_loop_exit]

    continue_loop:
        jmp dword ptr [arcane_battle_pass_loop_continue]
    }
}

} // namespace

bool install_battle_pass_override_hook() noexcept {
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
    arcane_battle_pass_loop_continue = base + loop_continue_rva;
    arcane_battle_pass_loop_exit = base + loop_exit_rva;

    hooking::inline_detour_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(base + row_render_tail_rva);
    specification.hook = arcane_battle_pass_row_probe;
    specification.expected = {
        std::byte{0x43}, std::byte{0x83}, std::byte{0xFB}, std::byte{0x09},
        std::byte{0x0F}, std::byte{0x85}, std::byte{0xDE}, std::byte{0xF0},
        std::byte{0xFF}, std::byte{0xFF}};
    specification.overwrite_size = 10U;
    hooking::installed_inline_detour installed{};
    if (!hooking::install_inline_detours(
            std::span<const hooking::inline_detour_spec>(&specification, 1),
            std::span<hooking::installed_inline_detour>(&installed, 1))) {
        arcane_battle_pass_loop_continue = 0;
        arcane_battle_pass_loop_exit = 0;
        ::InterlockedExchange(&hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&hook_state, 2);
    return true;
}

void publish_battle_pass_overrides(
    const ui::wire::widget_record* records,
    std::size_t count) noexcept {
    std::array<override_entry, override_catalog_capacity> next{};
    std::size_t next_index = 0;
    if (records != nullptr) {
        for (std::size_t index = 0;
             index < count && next_index < next.size();
             ++index) {
            const ui::wire::widget_record& record = records[index];
            if (record.kind != ui::widget_kind::label ||
                (record.resource_id & override_metadata_mask) != override_metadata_tag ||
                record.text[0] == '\0') {
                continue;
            }
            override_entry& entry = next[next_index++];
            entry.select_id = static_cast<std::int16_t>(
                record.resource_id & override_select_id_mask);
            entry.text = record.text;
            entry.text.back() = '\0';
            entry.valid = true;
        }
    }
    ::AcquireSRWLockExclusive(&override_lock);
    overrides = next;
    ::ReleaseSRWLockExclusive(&override_lock);
}

void reset_battle_pass_overrides() noexcept {
    ::AcquireSRWLockExclusive(&override_lock);
    overrides = {};
    ::ReleaseSRWLockExclusive(&override_lock);
}

} // namespace arcane::agent
