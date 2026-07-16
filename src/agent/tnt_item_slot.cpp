#include "tnt_item_slot.hpp"

#include <Windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

#include <arcane/contracts/tnt_native_contract.hpp>

#include "native_memory.hpp"

namespace arcane::agent {
namespace {

[[nodiscard]] bool lookup_item_data(
    std::uintptr_t base,
    std::uint32_t item_vnum,
    std::uintptr_t& item_data) noexcept {
    using namespace contracts::tnt;
    item_data = 0;
    if (base == 0 || item_vnum == 0 ||
        item_vnum > std::numeric_limits<std::uint16_t>::max()) {
        return false;
    }
    std::uintptr_t item_list_holder = 0;
    std::uintptr_t item_list = 0;
    if (!native_memory::read_pointer(base + item_data_list_global_rva, item_list_holder) ||
        !native_memory::read_pointer(item_list_holder, item_list)) {
        return false;
    }
    const std::uintptr_t lookup = base + item_lookup_rva;
    // MSVC inline assembly does not apply C++ reference semantics. Writing
    // directly to the `item_data` reference here overwrites the cached address
    // of the reference instead of the caller's value. Capture EAX in a plain
    // local first, then assign through the reference in C++.
    std::uintptr_t resolved_item_data = 0;
    __try {
        __asm {
            mov eax, item_list
            mov edx, item_vnum
            call lookup
            mov resolved_item_data, eax
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        resolved_item_data = 0;
    }
    item_data = resolved_item_data;
    return item_data != 0 && item_data != base + missing_item_data_rva &&
        native_memory::has_access(item_data, item_data_required_size, false);
}

} // namespace

bool configure_tnt_item_slot(
    std::uintptr_t base,
    std::uintptr_t widget,
    std::uint32_t item_vnum,
    std::uint32_t amount) noexcept {
    using namespace contracts::tnt;
    if (base == 0 || widget == 0 || item_vnum == 0 ||
        item_vnum > std::numeric_limits<std::uint16_t>::max() ||
        !native_memory::has_access(widget, icon_slot_required_size, true)) {
        return false;
    }

    std::uintptr_t slot_context = 0;
    if (!native_memory::read_pointer(base + item_slot_context_global_rva, slot_context)) {
        return false;
    }

    const std::uintptr_t initialize = base + item_slot_initialize_rva;
    std::uintptr_t item_data = 0;
    if (!lookup_item_data(base, item_vnum, item_data)) {
        return false;
    }

    std::uint16_t item_type = 0;
    std::uint16_t slot_auxiliary = 0;
    __try {
        item_type = *reinterpret_cast<const std::uint16_t*>(item_data + item_type_offset);
        slot_auxiliary = *reinterpret_cast<const std::uint16_t*>(
            item_data + item_slot_auxiliary_offset);
        // Match the stock/previous-SDK icon-slot constructor state before the
        // client allocates and attaches the slot data. In particular, the
        // interaction flag must be initialized before FUN_004cea00 runs.
        *reinterpret_cast<std::uint32_t*>(widget + 0x41U) = 0xFFFFFFFFU;
        *reinterpret_cast<std::uint32_t*>(widget + 0x60U) = 0;
        *reinterpret_cast<std::uint8_t*>(widget + 0x8CU) = 1;
        *reinterpret_cast<std::uint8_t*>(widget + item_slot_kind_offset) = item_slot_kind;
        *reinterpret_cast<std::uint16_t*>(widget + item_slot_type_offset) = item_type;
        *reinterpret_cast<std::uint16_t*>(widget + 0xB8U) =
            static_cast<std::uint16_t>(item_vnum);

        const std::uintptr_t slot_storage = widget + item_slot_storage_offset;
        __asm {
            movzx eax, slot_auxiliary
            push eax
            mov edx, slot_storage
            mov ecx, item_data
            mov eax, slot_context
            call initialize
        }

        std::uintptr_t slot_data = 0;
        if (!native_memory::read_pointer(slot_storage, slot_data) ||
            !native_memory::has_access(slot_data, item_slot_data_required_size, true)) {
            return false;
        }
        const std::uint16_t display_amount = amount > 1U
            ? static_cast<std::uint16_t>(std::min<std::uint32_t>(
                  amount,
                  std::numeric_limits<std::uint16_t>::max()))
            : std::numeric_limits<std::uint16_t>::max();
        *reinterpret_cast<std::uint16_t*>(slot_data + item_slot_amount_offset) = display_amount;
        *reinterpret_cast<std::uint8_t*>(widget + item_slot_kind_offset) = item_slot_kind;
        *reinterpret_cast<std::uint32_t*>(widget + 0xC0U) =
            *reinterpret_cast<const std::uint32_t*>(widget + 0xBCU);
        *reinterpret_cast<std::uint8_t*>(widget + 0x8CU) = 1;
        *reinterpret_cast<std::uint8_t*>(widget + 0xD0U) = 0;
        *reinterpret_cast<std::uint8_t*>(widget + 0x19U) = 1;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool resolve_tnt_item_name_from_data(
    std::uintptr_t item_data,
    char* output,
    std::size_t output_capacity) noexcept {
    using namespace contracts::tnt;
    if (item_data == 0 || output == nullptr || output_capacity < 2U ||
        output_capacity > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return false;
    }
    output[0] = '\0';
    std::uintptr_t name_pointer = 0;
    if (!native_memory::has_access(item_data, item_data_required_size, false) ||
        !native_memory::read_pointer(item_data + item_name_offset, name_pointer) ||
        name_pointer == 0) {
        return false;
    }

    // The localized item-name field is a pointer to the client's native
    // single-byte string, not a Delphi UnicodeString. Keep those bytes in the
    // client code page: assign_text() feeds them back through the client's own
    // MultiByteToWideChar path.
    for (std::size_t length = 0; length + 1U < output_capacity; ++length) {
        const std::uintptr_t character = name_pointer + length;
        if (!native_memory::has_access(character, sizeof(char), false)) {
            output[0] = '\0';
            return false;
        }
        char value = '\0';
        __try {
            value = *reinterpret_cast<const char*>(character);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            output[0] = '\0';
            return false;
        }
        output[length] = value;
        if (value == '\0') {
            return length != 0;
        }
    }
    output[0] = '\0';
    return false;
}

bool resolve_tnt_item_name(
    std::uintptr_t base,
    std::uint32_t item_vnum,
    char* output,
    std::size_t output_capacity) noexcept {
    if (output == nullptr || output_capacity < 2U ||
        output_capacity > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return false;
    }
    output[0] = '\0';
    std::uintptr_t item_data = 0;
    if (!lookup_item_data(base, item_vnum, item_data)) {
        return false;
    }
    return resolve_tnt_item_name_from_data(
        item_data, output, output_capacity);
}

bool configure_tnt_buff_slot(
    std::uintptr_t base,
    std::uintptr_t widget,
    std::uint32_t buff_card_id) noexcept {
    using namespace contracts::tnt;
    if (base == 0 || widget == 0 || buff_card_id == 0 ||
        buff_card_id > std::numeric_limits<std::uint16_t>::max() ||
        !native_memory::has_access(widget, icon_slot_required_size, true)) {
        return false;
    }

    std::uintptr_t card_list_holder = 0;
    std::uintptr_t card_list = 0;
    std::uintptr_t slot_context = 0;
    if (!native_memory::read_pointer(
            base + buff_card_data_list_global_rva, card_list_holder) ||
        !native_memory::read_pointer(card_list_holder, card_list) ||
        !native_memory::read_pointer(
            base + buff_card_slot_context_global_rva, slot_context)) {
        return false;
    }

    const std::uintptr_t lookup = base + buff_card_lookup_rva;
    const std::uintptr_t initialize = base + item_slot_initialize_rva;
    std::uintptr_t card_data = 0;
    __try {
        __asm {
            mov eax, card_list
            mov edx, buff_card_id
            call lookup
            mov card_data, eax
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        card_data = 0;
    }
    if (card_data == 0 || card_data == base + buff_card_missing_data_rva ||
        !native_memory::has_access(card_data, item_data_required_size, true)) {
        return false;
    }

    __try {
        const std::uint16_t resolved_card_id =
            *reinterpret_cast<const std::uint16_t*>(card_data);
        if (resolved_card_id != buff_card_id) {
            return false;
        }
        if (resolved_card_id == 5023U || resolved_card_id == 5024U ||
            resolved_card_id == 5025U) {
            *reinterpret_cast<std::uint16_t*>(
                card_data + buff_card_duration_offset) = 0;
        }

        const std::uint16_t slot_auxiliary =
            *reinterpret_cast<const std::uint16_t*>(
                card_data + buff_card_auxiliary_offset);
        *reinterpret_cast<std::uint32_t*>(widget + 0x60U) = 0;
        *reinterpret_cast<std::uint8_t*>(widget + item_slot_kind_offset) =
            buff_card_slot_kind;
        *reinterpret_cast<std::uint16_t*>(widget + item_slot_type_offset) = 0;
        *reinterpret_cast<std::uint16_t*>(widget + 0xB8U) = resolved_card_id;

        const std::uintptr_t slot_storage = widget + item_slot_storage_offset;
        __asm {
            movzx eax, slot_auxiliary
            push eax
            mov edx, slot_storage
            mov ecx, card_data
            mov eax, slot_context
            call initialize
        }

        std::uintptr_t slot_data = 0;
        if (!native_memory::read_pointer(slot_storage, slot_data) ||
            !native_memory::has_access(slot_data, 0x37U, true)) {
            return false;
        }
        *reinterpret_cast<std::uint16_t*>(slot_data + item_slot_amount_offset) =
            std::numeric_limits<std::uint16_t>::max();
        *reinterpret_cast<std::uint8_t*>(slot_data + 0x36U) =
            buff_card_slot_data_kind;
        *reinterpret_cast<std::uint32_t*>(widget + 0x41U) = 0xFFFFFFFFU;
        *reinterpret_cast<std::uint32_t*>(widget + 0xC0U) =
            *reinterpret_cast<const std::uint32_t*>(widget + 0xBCU);
        *reinterpret_cast<std::uint8_t*>(widget + 0x8CU) = 1;
        *reinterpret_cast<std::uint8_t*>(widget + 0xD0U) = 0;
        *reinterpret_cast<std::uint8_t*>(widget + 0x19U) = 1;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool dispatch_tnt_buff_slot_right_mouse(
    std::uintptr_t widget,
    bool pressed) noexcept {
    using namespace contracts::tnt;
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || widget == 0 ||
        !native_memory::has_access(widget, icon_slot_required_size, true)) {
        return false;
    }
    std::uintptr_t slot_data = 0;
    if (!native_memory::read_pointer(widget + item_slot_storage_offset, slot_data)) {
        return false;
    }

    const std::uintptr_t handler = base + (pressed
        ? buff_card_slot_mouse_rva
        : buff_card_slot_mouse_release_rva);
    if (!native_memory::has_access(handler, 1U, false, true)) {
        return false;
    }
    __try {
        if (pressed) {
            __asm {
                push 0
                xor ecx, ecx
                xor edx, edx
                mov dl, 0x10
                mov eax, widget
                call handler
            }
        } else {
            __asm {
                xor edx, edx
                mov eax, widget
                call handler
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace arcane::agent
