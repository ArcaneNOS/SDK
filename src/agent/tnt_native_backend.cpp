#include "tnt_native_backend.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>

#include <arcane/contracts/tnt_native_contract.hpp>

#include "agent_runtime.hpp"
#include "native_memory.hpp"
#include "tnt_native_api.hpp"
#include "tnt_item_slot.hpp"

namespace arcane::agent {
namespace {

constexpr std::uint32_t action_magic = 0x32544E54U; // TNT2

struct widget_contract final {
    std::uint32_t class_rva;
    std::uint32_t ctor_rva;
    std::size_t required_size;
};

[[nodiscard]] widget_contract contract_for(ui::widget_kind kind) noexcept {
    using namespace contracts::tnt;
    switch (kind) {
        case ui::widget_kind::panel:
            return {panel_class_rva, panel_ctor_rva, 0xAC};
        case ui::widget_kind::window:
            return {form_class_rva, form_ctor_rva, 0xCC};
        case ui::widget_kind::label:
            return {labels_class_rva, labels_ctor_rva, 0x98};
        case ui::widget_kind::icon_slot:
            return {icon_slot_class_rva, icon_slot_ctor_rva, icon_slot_required_size};
        case ui::widget_kind::text_button:
            return {text_button_class_rva, text_button_ctor_rva, 0x108};
        case ui::widget_kind::graphic_button:
        case ui::widget_kind::icon_button:
            return {graphic_button_class_rva, graphic_button_ctor_rva, 0xE4};
        case ui::widget_kind::gauge:
            return {gauge_class_rva, gauge_ctor_rva, 0xC0};
        default:
            return {};
    }
}

[[nodiscard]] std::uintptr_t resolve_root(std::uintptr_t base) noexcept {
    std::uintptr_t owner = 0;
    std::uintptr_t anchor = 0;
    std::uintptr_t root = 0;
    if (!native_memory::read_pointer(
            base + contracts::tnt::bottom_button_owner_global_rva,
            owner) ||
        !native_memory::read_pointer(
            owner + contracts::tnt::bottom_button_battle_pass_offset,
            anchor) ||
        !native_memory::read_pointer(anchor + 0x08U, root) ||
        !native_memory::has_access(root, 0x24, true)) {
        return 0;
    }
    std::uintptr_t vtable = 0;
    std::uintptr_t first_virtual = 0;
    if (!native_memory::read_pointer(root, vtable) ||
        !native_memory::read_pointer(vtable, first_virtual) ||
        !native_memory::has_access(first_virtual, 1U, false, true)) {
        return 0;
    }
    __try {
        const auto left = *reinterpret_cast<const std::int16_t*>(root + 0x10U);
        const auto top = *reinterpret_cast<const std::int16_t*>(root + 0x12U);
        const auto right = *reinterpret_cast<const std::int16_t*>(root + 0x14U);
        const auto bottom = *reinterpret_cast<const std::int16_t*>(root + 0x16U);
        const bool visible = *reinterpret_cast<const std::uint8_t*>(root + 0x18U) != 0;
        return visible && right > left && bottom > top &&
                right - left >= 640 && bottom - top >= 480
            ? root
            : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

[[nodiscard]] bool live_widget(
    const native_widget_node& node,
    const widget_contract& contract,
    std::uintptr_t base,
    std::uintptr_t parent) noexcept {
    if (node.object == 0 || node.parent != parent ||
        !native_memory::has_access(node.object, contract.required_size, true)) {
        return false;
    }
    std::uintptr_t expected_class = 0;
    if (!native_memory::read_pointer(base + contract.class_rva, expected_class)) {
        return false;
    }
    __try {
        return *reinterpret_cast<const std::uintptr_t*>(node.object) == expected_class &&
            *reinterpret_cast<const std::uintptr_t*>(node.object + 0x08) == parent;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] std::uintptr_t construct_widget(
    std::uintptr_t base,
    widget_contract contract,
    std::uintptr_t parent) noexcept {
    std::uintptr_t class_pointer = 0;
    if (contract.class_rva == 0 || contract.ctor_rva == 0 || parent == 0 ||
        !native_memory::read_pointer(base + contract.class_rva, class_pointer)) {
        return 0;
    }
    const std::uintptr_t constructor = base + contract.ctor_rva;
    std::uintptr_t object = 0;
    __try {
        __asm {
            mov ecx, parent
            mov dl, 1
            mov eax, class_pointer
            call constructor
            mov object, eax
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        object = 0;
    }
    native_widget_node probe{};
    probe.object = object;
    probe.parent = parent;
    return live_widget(probe, contract, base, parent) ? object : 0;
}

[[nodiscard]] bool set_boolean(
    std::uintptr_t base,
    std::uintptr_t object,
    std::uint32_t function_rva,
    bool value) noexcept {
    const std::uintptr_t function = base + function_rva;
    const std::uint8_t byte_value = value ? 1U : 0U;
    __try {
        __asm {
            mov eax, object
            mov dl, byte_value
            call function
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool assign_text(
    std::uintptr_t base,
    std::uintptr_t destination,
    const char* text,
    std::size_t capacity) noexcept {
    if (text == nullptr || capacity == 0) {
        return false;
    }
    const std::size_t length = ::strnlen_s(text, capacity);
    if (length >= capacity || length > std::numeric_limits<std::uint32_t>::max()) {
        return false;
    }
    const std::uintptr_t function = base + contracts::tnt::wide_from_pchar_len_rva;
    const std::uint32_t byte_count = static_cast<std::uint32_t>(length);
    __try {
        __asm {
            mov eax, destination
            mov edx, text
            mov ecx, byte_count
            call function
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool style_panel(
    std::uintptr_t base,
    std::uintptr_t panel,
    ui::panel_skin skin,
    std::uint32_t tint) noexcept {
    std::uintptr_t descriptor = 0;
    std::uintptr_t stretch = 0;
    const bool frame = skin == ui::panel_skin::frame;
    const std::uint32_t descriptor_rva = frame
        ? contracts::tnt::frame_descriptor_rva
        : contracts::tnt::body_descriptor_rva;
    const std::uint32_t stretch_rva = frame
        ? contracts::tnt::frame_stretch_descriptor_rva
        : contracts::tnt::body_stretch_descriptor_rva;
    if (!native_memory::read_pointer(base + descriptor_rva, descriptor) ||
        !native_memory::read_pointer(base + stretch_rva, stretch)) {
        return false;
    }
    const std::uintptr_t set_image = base + contracts::tnt::panel_set_image_rva;
    const std::uintptr_t set_mode = base + contracts::tnt::panel_set_mode_rva;
    const std::uintptr_t set_stretch = base + contracts::tnt::panel_set_stretch_rva;
    __try {
        *reinterpret_cast<std::uint32_t*>(panel + 0x51) = contracts::tnt::frame_sheet;
        if (tint != 0) {
            *reinterpret_cast<std::uint32_t*>(panel + 0x41) = tint;
        }
        __asm {
            mov ecx, descriptor
            xor edx, edx
            mov eax, panel
            call set_image
            mov dl, 5
            mov eax, panel
            call set_mode
            mov edx, stretch
            mov eax, panel
            call set_stretch
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool configure_classic_window(
    std::uintptr_t base,
    std::uintptr_t form,
    std::int32_t width) noexcept {
    if (width <= 0 || !native_memory::has_access(form, 0xCCU, true)) {
        return false;
    }
    const std::uintptr_t enable_move = base + contracts::tnt::form_enable_move_rva;
    constexpr std::uint8_t enabled = 1U;
    __try {
        __asm {
            mov dl, enabled
            mov eax, form
            call enable_move
        }
        *reinterpret_cast<std::uint8_t*>(form + 0xB6U) = 0U;
        *reinterpret_cast<std::uint8_t*>(form + 0xC8U) = 0U;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    std::uintptr_t caption = 0;
    if (!native_memory::read_pointer(form + 0xB0U, caption) ||
        !native_memory::has_access(caption, 0xB9U, true) ||
        !tnt_native::set_bounds(base, caption, {0, 0, width, 28})) {
        return false;
    }
    __try {
        *reinterpret_cast<std::uint8_t*>(caption + 0x83U) = 0U;
        *reinterpret_cast<std::uint32_t*>(caption + 0x86U) = 0xFF181818U;
        *reinterpret_cast<std::uint32_t*>(caption + 0x8AU) = 0xFF0B0B0BU;
        *reinterpret_cast<std::uint32_t*>(caption + 0x8EU) = 0xFF343434U;
        *reinterpret_cast<std::uint32_t*>(caption + 0x92U) = 0xFF181818U;
        *reinterpret_cast<std::uint32_t*>(caption + 0x96U) = 0xFF5A4B2CU;
        *reinterpret_cast<std::uint32_t*>(caption + 0x9AU) = 0xFF0B0B0BU;
        *reinterpret_cast<std::uint32_t*>(caption + 0xA0U) = 0xFFFFFFFFU;
        *reinterpret_cast<std::uint32_t*>(caption + 0xA4U) = 0xFF292523U;
        *reinterpret_cast<std::uint8_t*>(caption + 0xB8U) = 0U;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return set_boolean(
        base, caption, contracts::tnt::set_interactive_rva, true);
}

[[nodiscard]] bool configure_label_style(
    std::uintptr_t label,
    const ui::wire::widget_record& record) noexcept {
    if (record.color == 0 && record.text_scale == 0 &&
        record.text_font == 0 && record.text_effect == 0) {
        return true;
    }
    if (!native_memory::has_access(label, 0x7DU, true)) {
        return false;
    }
    __try {
        auto* style = reinterpret_cast<std::uint8_t*>(label + 0x72U);
        if (record.text_scale != 0) style[0] = record.text_scale;
        if (record.text_font != 0) style[1] = record.text_font;
        if (record.color != 0) {
            *reinterpret_cast<std::uint32_t*>(style + 2U) = record.color;
        }
        if (record.text_effect != 0) style[10] = record.text_effect;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool configure_close_button(
    std::uintptr_t base,
    std::uintptr_t button) noexcept {
    constexpr std::array<std::uint32_t, 3> descriptor_rvas{{
        contracts::tnt::close_normal_descriptor_rva,
        contracts::tnt::close_hover_descriptor_rva,
        contracts::tnt::close_down_descriptor_rva,
    }};
    const std::uintptr_t set_state_count =
        base + contracts::tnt::graphic_button_set_state_count_rva;
    const std::uintptr_t set_state_image = base + contracts::tnt::panel_set_image_rva;
    constexpr std::uint16_t state_count = 3;
    __try {
        *reinterpret_cast<std::uint32_t*>(button + 0x51U) = contracts::tnt::frame_sheet;
        *reinterpret_cast<std::uint32_t*>(button + 0x41U) = 0xFFFFFFFFU;
        __asm {
            mov dx, state_count
            mov eax, button
            call set_state_count
        }
        for (std::uint16_t index = 0; index < state_count; ++index) {
            std::uintptr_t descriptor = 0;
            if (!native_memory::read_pointer(base + descriptor_rvas[index], descriptor)) {
                return false;
            }
            __asm {
                mov ecx, descriptor
                mov dx, index
                mov eax, button
                call set_state_image
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool configure_title_favorite_checkbox(
    std::uintptr_t base,
    std::uintptr_t button,
    bool checked) noexcept {
    std::uintptr_t descriptor_base = 0;
    std::uintptr_t vtable = 0;
    std::uintptr_t set_checked = 0;
    if (!native_memory::read_pointer(
            base + contracts::tnt::title_favorite_active_check_descriptor_pointer_rva,
            descriptor_base) ||
        !native_memory::has_access(descriptor_base, 16U, false) ||
        !native_memory::read_pointer(button, vtable) ||
        !native_memory::read_pointer(vtable + 0x50U, set_checked) ||
        !native_memory::has_access(set_checked, 1U, false, true)) {
        return false;
    }

    const std::uintptr_t set_state_count =
        base + contracts::tnt::graphic_button_set_state_count_rva;
    const std::uintptr_t set_state_image = base + contracts::tnt::panel_set_image_rva;
    constexpr std::uint16_t state_count = 2;
    const std::uint32_t checked_value = checked ? 1U : 0U;
    __try {
        *reinterpret_cast<std::uint32_t*>(button + 0x51U) = contracts::tnt::frame_sheet;
        __asm {
            mov dx, state_count
            mov eax, button
            call set_state_count
        }
        for (std::uint16_t index = 0; index < state_count; ++index) {
            const std::uintptr_t descriptor = descriptor_base + index * 8U;
            __asm {
                mov ecx, descriptor
                mov dx, index
                mov eax, button
                call set_state_image
            }
        }

        // Preserve the stock check-button behavior and storage layout used by
        // the original title window integration.
        *reinterpret_cast<std::uint8_t*>(button + 0xE0U) = 1U;
        *reinterpret_cast<std::uintptr_t*>(button + 0xD0U) = 0;
        *reinterpret_cast<std::uintptr_t*>(button + 0xD4U) = 0;
        *reinterpret_cast<std::uintptr_t*>(button + 0xD8U) = 0;
        *reinterpret_cast<std::uintptr_t*>(button + 0xDCU) = 0;
        *reinterpret_cast<std::uint8_t*>(button + 0xCAU) = 0U;
        __asm {
            mov eax, button
            mov ecx, dword ptr [eax]
            mov edx, checked_value
            call dword ptr [ecx + 0x50]
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool configure_static_sprite_slot(
    std::uintptr_t base,
    std::uintptr_t slot,
    const ui::wire::widget_record& record) noexcept {
    if (record.resource_id == 0 ||
        !native_memory::has_access(slot, contracts::tnt::icon_slot_required_size, true)) {
        return false;
    }
    const std::uintptr_t set_primary_image =
        base + contracts::tnt::icon_slot_set_primary_image_rva;
    if (!native_memory::has_access(set_primary_image, 1U, false, true)) {
        return false;
    }
    const std::uintptr_t descriptor = reinterpret_cast<std::uintptr_t>(
        &record.sprite_states[0]);
    __try {
        *reinterpret_cast<std::uint8_t*>(slot + 0xB4U) = 0U;
        *reinterpret_cast<std::uint16_t*>(slot + 0xB8U) = 0U;
        *reinterpret_cast<std::uint32_t*>(slot + 0x51U) = record.resource_id;
        __asm {
            mov edx, descriptor
            mov eax, slot
            call set_primary_image
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool configure_gauge_skin(
    std::uintptr_t base,
    std::uintptr_t gauge) noexcept {
    std::uintptr_t track = 0;
    std::uintptr_t fill = 0;
    if (!native_memory::read_pointer(
            base + contracts::tnt::gauge_track_descriptor_rva, track) ||
        !native_memory::read_pointer(
            base + contracts::tnt::gauge_fill_descriptor_rva, fill)) {
        return false;
    }
    const std::uintptr_t set_track = base + contracts::tnt::gauge_set_track_rva;
    const std::uintptr_t set_fill = base + contracts::tnt::gauge_set_fill_rva;
    __try {
        *reinterpret_cast<std::uint32_t*>(gauge + 0x51U) = contracts::tnt::gauge_sheet;
        __asm {
            mov eax, gauge
            mov edx, track
            call set_track
            mov eax, gauge
            mov edx, fill
            call set_fill
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct text_button_palette final {
    std::uint32_t tint;
    std::uint32_t border_dark;
    std::uint32_t border_light;
    std::uint32_t shadow;
};

[[nodiscard]] constexpr text_button_palette palette_for(
    ui::button_skin skin) noexcept {
    switch (skin) {
        case ui::button_skin::tab_active:
            return {0xFF4A4030U, 0xFF17130FU, 0xFF8A744CU, 0xFF000000U};
        case ui::button_skin::tab_inactive:
            return {0xFF242424U, 0xFF0E0E0EU, 0xFF55504AU, 0xFF000000U};
        case ui::button_skin::navigation_active:
            return {0xFF4A3B20U, 0xFF171006U, 0xFF9A7B39U, 0xFF000000U};
        case ui::button_skin::navigation_inactive:
            return {0xFF202020U, 0xFF0B0B0BU, 0xFF46413CU, 0xFF000000U};
        case ui::button_skin::specialist_active:
            return {0xFFFFC24AU, 0xFF8A4A0EU, 0xFFFFD978U, 0xFF000000U};
        case ui::button_skin::specialist_inactive:
            return {0xFF4E8BDAU, 0xFF143A66U, 0xFF7EB5FFU, 0xFF000000U};
        case ui::button_skin::specialist_locked:
            return {0xFF707070U, 0xFF303030U, 0xFF747474U, 0xFF000000U};
        case ui::button_skin::upgrade_booster_idle:
            return {0xFF77623DU, 0xFF3A3022U, 0xFFFFD274U, 0xFF1C1712U};
        case ui::button_skin::upgrade_booster_active:
            return {0xFF4D865EU, 0xFF3A3022U, 0xFFA8E1B5U, 0xFF1C1712U};
        case ui::button_skin::upgrade_booster_disabled:
            return {0xFF55514BU, 0xFF3A3022U, 0xFFFFD274U, 0xFF1C1712U};
        case ui::button_skin::postbox_header:
            return {0xFF3D86B7U, 0xFF2B6080U, 0xFF5596B5U, 0xFF173B50U};
        case ui::button_skin::native_standard:
        case ui::button_skin::none:
        default:
            return {0xFF363636U, 0xFF101010U, 0xFF68615AU, 0xFF000000U};
    }
}

[[nodiscard]] bool configure_text_button(
    std::uintptr_t base,
    std::uintptr_t button,
    ui::button_skin skin) noexcept {
    std::uintptr_t descriptor_base = 0;
    if (!native_memory::read_pointer(
            base + contracts::tnt::text_button_descriptor_pointer_rva,
            descriptor_base) ||
        !native_memory::has_access(descriptor_base, 16U, false)) {
        return false;
    }

    const text_button_palette palette = palette_for(skin);
    const std::uintptr_t set_state_count =
        base + contracts::tnt::graphic_button_set_state_count_rva;
    const std::uintptr_t set_state_image = base + contracts::tnt::panel_set_image_rva;
    constexpr std::uint16_t state_count = 2;
    __try {
        *reinterpret_cast<std::uint32_t*>(button + 0x51U) =
            contracts::tnt::text_button_sheet;
        __asm {
            mov dx, state_count
            mov eax, button
            call set_state_count
        }
        for (std::uint16_t index = 0; index < state_count; ++index) {
            const std::uintptr_t descriptor = descriptor_base + index * 8U;
            __asm {
                mov ecx, descriptor
                mov dx, index
                mov eax, button
                call set_state_image
            }
        }
        *reinterpret_cast<std::uint8_t*>(button + 0xE8U) = 0U;
        *reinterpret_cast<std::uint32_t*>(button + 0xE0U) = palette.border_dark;
        *reinterpret_cast<std::uint32_t*>(button + 0xE4U) = palette.border_light;
        *reinterpret_cast<std::uint32_t*>(button + 0xECU) = 0xFFFFFFFFU;
        *reinterpret_cast<std::uint32_t*>(button + 0xF0U) = palette.shadow;
        *reinterpret_cast<std::uint8_t*>(button + 0xEBU) = 4U;
        *reinterpret_cast<std::uint8_t*>(button + 0xF4U) = 3U;
        *reinterpret_cast<std::uint8_t*>(button + 0xC8U) = 0U;
        *reinterpret_cast<std::uint8_t*>(button + 0x40U) = 3U;
        *reinterpret_cast<std::uint32_t*>(button + 0x41U) = palette.tint;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool set_gauge(
    std::uintptr_t base,
    std::uintptr_t gauge,
    std::int32_t value,
    std::int32_t maximum) noexcept {
    maximum = std::max(maximum, 1);
    value = std::clamp(value, 0, maximum);
    const std::uintptr_t set_maximum = base + contracts::tnt::gauge_set_max_rva;
    const std::uintptr_t set_value = base + contracts::tnt::gauge_set_value_rva;
    __try {
        __asm {
            mov eax, gauge
            mov edx, maximum
            call set_maximum
            mov eax, gauge
            mov edx, value
            call set_value
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool configure_icon_button(
    std::uintptr_t base,
    std::uintptr_t button,
    const ui::wire::widget_record& record) noexcept {
    if (record.resource_id == 0) {
        return false;
    }
    const std::uintptr_t set_state_count =
        base + contracts::tnt::graphic_button_set_state_count_rva;
    const std::uintptr_t set_state_image = base + contracts::tnt::panel_set_image_rva;
    constexpr std::uint16_t state_count = 3;
    __try {
        *reinterpret_cast<std::uint32_t*>(button + 0x51U) = record.resource_id;
        *reinterpret_cast<std::uint32_t*>(button + 0x41U) = 0xFFFFFFFFU;
        *reinterpret_cast<std::uint32_t*>(button + 0x60U) = 0U;
        __asm {
            mov dx, state_count
            mov eax, button
            call set_state_count
        }
        for (std::uint16_t index = 0; index < state_count; ++index) {
            const std::uintptr_t descriptor = reinterpret_cast<std::uintptr_t>(
                &record.sprite_states[index]);
            __asm {
                mov ecx, descriptor
                mov dx, index
                mov eax, button
                call set_state_image
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

extern "C" void __cdecl dispatch_ui_action(native_action_context* context) noexcept {
    __try {
        if (context == nullptr || context->magic != action_magic || context->action == 0) {
            return;
        }
        if (context->local_handler != nullptr) {
            context->local_handler(context->action, context->argument);
        } else {
            const bool queued = runtime().emit_native_action(
                context->feature,
                context->action,
                context->argument);
            (void)queued;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

extern "C" __declspec(naked) void generic_ui_action_handler() {
    __asm {
        pushfd
        pushad
        push eax
        call dispatch_ui_action
        add esp, 4
        popad
        popfd
        mov eax, 1
        ret
    }
}

[[nodiscard]] bool configure_widget(
    std::uintptr_t base,
    ipc::feature_id feature,
    const ui::wire::widget_record& record,
    native_widget_node& node,
    bool created,
    native_local_action_handler local_handler) noexcept {
    ui::bounds requested_bounds = record.rectangle;
    bool update_bounds = created || !node.bounds_initialized;
    if (!update_bounds && record.kind == ui::widget_kind::window) {
        const bool size_changed = node.configured_bounds.width != record.rectangle.width ||
            node.configured_bounds.height != record.rectangle.height;
        if (size_changed) {
            ui::bounds current{};
            if (!tnt_native::read_bounds(node.object, current)) {
                return false;
            }
            requested_bounds.x = current.x;
            requested_bounds.y = current.y;
            update_bounds = true;
        }
    } else if (!update_bounds) {
        update_bounds = node.configured_bounds.x != record.rectangle.x ||
            node.configured_bounds.y != record.rectangle.y ||
            node.configured_bounds.width != record.rectangle.width ||
            node.configured_bounds.height != record.rectangle.height;
    }
    if (update_bounds && !tnt_native::set_bounds(base, node.object, requested_bounds)) {
        return false;
    }
    node.configured_bounds = record.rectangle;
    node.bounds_initialized = true;

    if (created && record.kind == ui::widget_kind::panel &&
        !style_panel(
            base,
            node.object,
            static_cast<ui::panel_skin>(record.visual_style),
            record.color)) {
        return false;
    }
    if (created && record.kind == ui::widget_kind::window &&
        !style_panel(base, node.object, ui::panel_skin::frame, 0)) {
        return false;
    }
    if (record.kind == ui::widget_kind::window &&
        !configure_classic_window(base, node.object, record.rectangle.width)) {
        return false;
    }

    std::uint64_t content_signature = 1469598103934665603ULL;
    const auto mix = [&content_signature](const void* data, std::size_t size) noexcept {
        const auto* bytes = static_cast<const std::uint8_t*>(data);
        for (std::size_t index = 0; index < size; ++index) {
            content_signature ^= bytes[index];
            content_signature *= 1099511628211ULL;
        }
    };
    mix(record.text.data(), ::strnlen_s(record.text.data(), record.text.size()));
    mix(&record.resource_id, sizeof(record.resource_id));
    mix(&record.amount, sizeof(record.amount));
    mix(&record.value, sizeof(record.value));
    mix(&record.maximum, sizeof(record.maximum));
    mix(&record.visual_style, sizeof(record.visual_style));
    mix(&record.color, sizeof(record.color));
    mix(&record.text_scale, sizeof(record.text_scale));
    mix(&record.text_font, sizeof(record.text_font));
    mix(&record.text_effect, sizeof(record.text_effect));
    mix(record.sprite_states.data(), sizeof(record.sprite_states));
    const bool content_changed = created || node.content_signature != content_signature;

    switch (record.kind) {
        case ui::widget_kind::label:
            if (content_changed &&
                !assign_text(base, node.object + 0x88, record.text.data(), record.text.size())) {
                return false;
            }
            if (content_changed && !configure_label_style(node.object, record)) {
                return false;
            }
            break;
        case ui::widget_kind::text_button:
            if (content_changed &&
                !assign_text(base, node.object + 0x100, record.text.data(), record.text.size())) {
                return false;
            }
            if (content_changed && !configure_text_button(
                    base,
                    node.object,
                    static_cast<ui::button_skin>(record.visual_style))) {
                return false;
            }
            break;
        case ui::widget_kind::icon_slot: {
            if (content_changed) {
                const bool visible =
                    (record.flags & ui::wire::widget_visible) != 0;
                if (!visible && record.resource_id == 0) {
                    break;
                }
                const auto content_kind = static_cast<ui::slot_content_kind>(
                    record.visual_style);
                bool configured = false;
                switch (content_kind) {
                    case ui::slot_content_kind::item:
                        configured = configure_tnt_item_slot(
                            base, node.object, record.resource_id, record.amount);
                        break;
                    case ui::slot_content_kind::buff_card:
                        configured = configure_tnt_buff_slot(
                            base, node.object, record.resource_id);
                        break;
                    case ui::slot_content_kind::static_sprite:
                        configured = configure_static_sprite_slot(
                            base, node.object, record);
                        break;
                    default:
                        break;
                }
                if (!configured) {
                    return false;
                }
            }
            break;
        }
        case ui::widget_kind::gauge:
            if (created && !configure_gauge_skin(base, node.object)) {
                return false;
            }
            if (content_changed && !set_gauge(
                    base, node.object, record.value, record.maximum)) {
                return false;
            }
            break;
        case ui::widget_kind::graphic_button:
            switch (static_cast<ui::button_skin>(record.visual_style)) {
                case ui::button_skin::window_close:
                    if (created && !configure_close_button(base, node.object)) {
                        return false;
                    }
                    break;
                case ui::button_skin::title_favorite_unchecked:
                case ui::button_skin::title_favorite_checked:
                    if (content_changed && !configure_title_favorite_checkbox(
                            base,
                            node.object,
                            static_cast<ui::button_skin>(record.visual_style) ==
                                ui::button_skin::title_favorite_checked)) {
                        return false;
                    }
                    break;
                default:
                    break;
            }
            break;
        case ui::widget_kind::icon_button:
            if (content_changed && !configure_icon_button(base, node.object, record)) {
                return false;
            }
            break;
        default:
            break;
    }
    node.content_signature = content_signature;

    const bool button = record.kind == ui::widget_kind::text_button ||
        record.kind == ui::widget_kind::graphic_button ||
        record.kind == ui::widget_kind::icon_button;
    if (button) {
        const std::uint32_t action_argument = record.action_argument != 0
            ? record.action_argument
            : record.id.slot;
        node.action = {
            action_magic, feature, 0, record.action, action_argument, local_handler};
        __try {
            *reinterpret_cast<std::uintptr_t*>(node.object + 0xB8) =
                reinterpret_cast<std::uintptr_t>(generic_ui_action_handler);
            *reinterpret_cast<std::uintptr_t*>(node.object + 0xBC) =
                reinterpret_cast<std::uintptr_t>(&node.action);
            if (feature == ipc::feature_id::specialist_build_sets &&
                record.kind == ui::widget_kind::text_button) {
                *reinterpret_cast<std::uint32_t*>(node.object + 0x60) =
                    record.action == 0x0102U ? 2U : 1U;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    const bool enabled = (record.flags & ui::wire::widget_enabled) != 0;
    const bool visible = (record.flags & ui::wire::widget_visible) != 0;
    return set_boolean(
               base,
               node.object,
               contracts::tnt::set_interactive_rva,
               enabled && (!button || record.action != 0)) &&
        set_boolean(base, node.object, contracts::tnt::set_visible_rva, visible);
}

} // namespace

[[nodiscard]] bool valid_embedded_root(std::uintptr_t root) noexcept {
    // Same bounds as stock_widget_view::live: a root that a caller held across a
    // UI teardown still looks like an object to the page allocator, and adopting
    // it would hang a whole subtree off a dead parent.
    std::uintptr_t vtable = 0;
    std::uintptr_t first_virtual = 0;
    return !native_memory::client_image_contains(root) &&
        native_memory::has_access(root, 0x24U, true) &&
        native_memory::read_pointer(root, vtable) &&
        native_memory::client_image_contains(vtable) &&
        native_memory::read_pointer(vtable, first_virtual) &&
        native_memory::client_image_contains(first_virtual) &&
        native_memory::has_access(first_virtual, 1U, false, true);
}

void release_nodes(
    std::uintptr_t base,
    native_widget_node* nodes,
    std::size_t capacity) noexcept {
    if (nodes == nullptr) {
        return;
    }
    for (std::size_t index = 0; index < capacity; ++index) {
        native_widget_node& node = nodes[index];
        if (node.object != 0) {
            const widget_contract contract = contract_for(node.kind);
            if (contract.class_rva != 0 && live_widget(node, contract, base, node.parent)) {
                (void)set_boolean(
                    base, node.object, contracts::tnt::set_visible_rva, false);
            }
        }
        node = {};
    }
}

[[nodiscard]] bool commit_tnt_tree_to_root(
    ipc::feature_id feature,
    std::uintptr_t root,
    const ui::wire::widget_record* records,
    std::size_t count,
    native_widget_node* nodes,
    std::size_t capacity,
    std::uintptr_t& root_lease,
    native_local_action_handler local_handler) noexcept {
    if (root == 0 || records == nullptr || nodes == nullptr || count > capacity) {
        return false;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || !tnt_native::verify_contract(base)) {
        return false;
    }
    if (root_lease != root) {
        release_nodes(base, nodes, capacity);
        root_lease = root;
    }

    for (std::size_t index = 0; index < count; ++index) {
        const ui::wire::widget_record& record = records[index];
        if (record.id.slot != index + 1 || record.id.generation == 0) {
            return false;
        }
        std::uintptr_t parent = root;
        if (record.parent.slot != 0) {
            const std::size_t parent_index = record.parent.slot - 1;
            if (parent_index >= index || record.parent.generation != record.id.generation ||
                nodes[parent_index].object == 0) {
                return false;
            }
            parent = nodes[parent_index].object;
        }

        const widget_contract contract = contract_for(record.kind);
        if (contract.class_rva == 0) {
            return false;
        }
        native_widget_node& node = nodes[index];
        bool created = false;
        if (node.id.slot != record.id.slot || node.kind != record.kind ||
            !live_widget(node, contract, base, parent)) {
            if (node.object != 0) {
                const widget_contract old_contract = contract_for(node.kind);
                if (old_contract.class_rva != 0 &&
                    live_widget(node, old_contract, base, node.parent)) {
                    (void)set_boolean(
                        base, node.object, contracts::tnt::set_visible_rva, false);
                }
            }
            node = {};
            node.object = construct_widget(base, contract, parent);
            if (node.object == 0) {
                return false;
            }
            node.parent = parent;
            node.id = record.id;
            node.kind = record.kind;
            created = true;
        } else {
            node.id = record.id;
        }
        if (!configure_widget(base, feature, record, node, created, local_handler)) {
            (void)set_boolean(base, node.object, contracts::tnt::set_visible_rva, false);
            return false;
        }
    }

    for (std::size_t index = count; index < capacity; ++index) {
        native_widget_node& node = nodes[index];
        if (node.object != 0) {
            const widget_contract contract = contract_for(node.kind);
            if (contract.class_rva != 0 && live_widget(node, contract, base, node.parent)) {
                (void)set_boolean(base, node.object, contracts::tnt::set_visible_rva, false);
            }
            node = {};
        }
    }
    return true;
}

bool commit_tnt_tree(
    ipc::feature_id feature,
    const ui::wire::widget_record* records,
    std::size_t count,
    native_widget_node* nodes,
    std::size_t capacity,
    std::uintptr_t& root_lease,
    native_local_action_handler local_handler) noexcept {
    if (records == nullptr || nodes == nullptr || count > capacity) {
        return false;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || !tnt_native::verify_contract(base)) {
        return false;
    }
    const std::uintptr_t root = resolve_root(base);
    if (root == 0) {
        return false;
    }
    return commit_tnt_tree_to_root(
        feature, root, records, count, nodes, capacity, root_lease, local_handler);
}

bool commit_tnt_tree_under(
    ipc::feature_id feature,
    std::uintptr_t stock_parent,
    const ui::wire::widget_record* records,
    std::size_t count,
    native_widget_node* nodes,
    std::size_t capacity,
    std::uintptr_t& parent_lease,
    native_local_action_handler local_handler) noexcept {
    if (!valid_embedded_root(stock_parent)) {
        return false;
    }
    return commit_tnt_tree_to_root(
        feature,
        stock_parent,
        records,
        count,
        nodes,
        capacity,
        parent_lease,
        local_handler);
}

bool node_still_live(const native_widget_node& node) noexcept {
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || node.object == 0) {
        return false;
    }
    const widget_contract contract = contract_for(node.kind);
    return contract.class_rva != 0 && live_widget(node, contract, base, node.parent);
}

void release_tnt_tree(
    native_widget_node* nodes,
    std::size_t capacity,
    std::uintptr_t& root_lease) noexcept {
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base != 0 && tnt_native::verify_contract(base)) {
        release_nodes(base, nodes, capacity);
    } else if (nodes != nullptr) {
        std::fill_n(nodes, capacity, native_widget_node{});
    }
    root_lease = 0;
}

} // namespace arcane::agent
