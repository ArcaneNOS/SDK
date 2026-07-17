#include "upgrade_booster.hpp"

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string_view>
#include <type_traits>
#include <utility>

#include <arcane/contracts/delphi_runtime_contract.hpp>
#include <arcane/contracts/tnt_native_contract.hpp>
#include <arcane/contracts/upgrade_booster_contract.hpp>
#include <arcane/ipc/protocol.hpp>
#include <arcane/ui/wire.hpp>

#include "feature_gate.hpp"
#include "hooking/relative_call.hpp"
#include "native_memory.hpp"
#include "stock_widget_view.hpp"
#include "tnt_native_api.hpp"
#include "tnt_native_backend.hpp"
#include "upgrade_packet_rewriter.hpp"

namespace arcane::agent {
namespace {

using namespace contracts::upgrade_booster;

constexpr std::size_t embedded_node_capacity = 7U;
constexpr std::uint32_t toggle_equipment_action = 0x0301U;
constexpr std::uint32_t toggle_card_action = 0x0302U;
constexpr std::uint32_t booster_panel_tint = 0xFF302A23U;
constexpr std::uint32_t booster_title_color = 0xFFF3E9D1U;
constexpr std::uint32_t booster_detail_color = 0xFFD5C7ACU;
constexpr std::uint32_t booster_accent_color = 0xFFFFD274U;
constexpr std::uint32_t booster_info_color = 0xFFF38C30U;

struct booster_material final {
    std::uint32_t item_vnum;
    std::uint32_t amount;
    const char* name;
};

constexpr std::array equipment_materials{
    booster_material{2723U, 10U, "Simple Shell Powder"},
    booster_material{2723U, 20U, "Simple Shell Powder"},
    booster_material{2723U, 30U, "Simple Shell Powder"},
    booster_material{2724U, 20U, "Shell Powder"},
    booster_material{2724U, 30U, "Shell Powder"},
    booster_material{2725U, 20U, "Improved Shell Powder"},
    booster_material{2725U, 30U, "Improved Shell Powder"},
    booster_material{2726U, 15U, "Legendary Shell Powder"},
};

constexpr std::array specialist_materials{
    booster_material{2177U, 5U, "Red Gunk"},
    booster_material{2177U, 7U, "Red Gunk"},
    booster_material{2177U, 9U, "Red Gunk"},
    booster_material{2177U, 12U, "Red Gunk"},
    booster_material{2180U, 10U, "Green Gunk"},
    booster_material{2180U, 13U, "Green Gunk"},
    booster_material{2180U, 16U, "Green Gunk"},
    booster_material{2180U, 19U, "Green Gunk"},
    booster_material{2180U, 22U, "Green Gunk"},
    booster_material{2179U, 15U, "Blue Gunk"},
    booster_material{2179U, 20U, "Blue Gunk"},
    booster_material{2179U, 30U, "Blue Gunk"},
};

struct embedded_tree_state final {
    std::array<native_widget_node, embedded_node_capacity> nodes{};
    std::uintptr_t parent_lease = 0;
};

struct equipment_layout_state final {
    std::uintptr_t widget = 0;
    stock_widget_border window{};
    stock_widget_border button{};
    bool window_captured = false;
    bool button_captured = false;
    bool expanded = false;
};

struct bet_navigation_state final {
    std::uintptr_t navigation = 0;
    std::uintptr_t button = 0;
    bool visible = false;
    bool handling_click = false;
    bool captured = false;
    bool suppressed = false;
};

struct selected_upgrade final {
    std::uint32_t window_data = 0;
    std::uint32_t identity = 0;
    std::uint8_t level = 0;
    bool has_selection = false;
    bool busy = true;
    const booster_material* material = nullptr;
};

extern "C" {
std::uintptr_t arcane_upgrade_original_send = 0;
std::uintptr_t arcane_upgrade_ansi_from_pchar_len = 0;
std::uintptr_t arcane_upgrade_ansi_clear = 0;
std::uintptr_t arcane_card_upgrade_open_original = 0;
std::uintptr_t arcane_equipment_upgrade_open_original = 0;
}

alignas(4) volatile LONG installation_state = 0;
alignas(4) volatile LONG booster_enabled = 0;
alignas(4) volatile LONG rendered_button_active = 0;
alignas(4) volatile LONG active_widget_kind = 0;

// All fields below are touched only by the stock UI thread.
embedded_tree_state card_tree{};
embedded_tree_state equipment_tree{};
equipment_layout_state equipment_layout{};
bet_navigation_state bet_navigation{};
std::uint32_t selection_identity = 0;
std::uint32_t selection_window_data = 0;
std::uint8_t selection_level = 0;
ULONGLONG scroll_selector_last_seen = 0;
bool equipment_opened_from_scroll = false;

template <typename T>
[[nodiscard]] bool read_value(std::uintptr_t address, T& output) noexcept {
    static_assert(std::is_trivially_copyable_v<T>);
    output = {};
    if (!native_memory::has_access(address, sizeof(T), false)) {
        return false;
    }
    __try {
        std::memcpy(&output, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        output = {};
        return false;
    }
}

[[nodiscard]] bool valid_widget(
    std::uintptr_t base,
    std::uintptr_t widget,
    std::uint32_t global_rva,
    std::uint32_t vtable_rva,
    std::size_t required_size) noexcept {
    std::uintptr_t singleton = 0;
    std::uintptr_t vtable = 0;
    return native_memory::read_pointer(base + global_rva, singleton) && singleton == widget &&
        native_memory::has_access(widget, required_size, true) &&
        native_memory::read_pointer(widget, vtable) && vtable == base + vtable_rva;
}

[[nodiscard]] int widget_kind(std::uintptr_t base, std::uintptr_t widget) noexcept {
    if (valid_widget(
            base, widget, card_global_rva, card_vtable_rva, card_required_size)) {
        return 2;
    }
    if (valid_widget(
            base,
            widget,
            equipment_global_rva,
            equipment_vtable_rva,
            equipment_required_size)) {
        return 1;
    }
    return 0;
}

[[nodiscard]] bool replace_open_vtable_slot(
    std::uintptr_t base,
    std::uint32_t vtable_rva,
    std::uintptr_t expected,
    std::uintptr_t replacement) noexcept {
    auto* slot = reinterpret_cast<void* volatile*>(
        base + vtable_rva + widget_open_vtable_offset);
    if (expected == 0 || replacement == 0 ||
        !native_memory::has_access(
            reinterpret_cast<std::uintptr_t>(slot), sizeof(void*), false)) {
        return false;
    }

    DWORD old_protection = 0;
    if (::VirtualProtect(
            const_cast<void**>(slot),
            sizeof(void*),
            PAGE_EXECUTE_READWRITE,
            &old_protection) == FALSE) {
        return false;
    }
    void* previous = ::InterlockedCompareExchangePointer(
        slot,
        reinterpret_cast<void*>(replacement),
        reinterpret_cast<void*>(expected));
    const bool exchanged = previous == reinterpret_cast<void*>(expected);
    const bool flushed = !exchanged || ::FlushInstructionCache(
        ::GetCurrentProcess(), const_cast<void**>(slot), sizeof(void*)) != FALSE;
    DWORD ignored = 0;
    const bool restored = ::VirtualProtect(
        const_cast<void**>(slot), sizeof(void*), old_protection, &ignored) != FALSE;
    return exchanged && flushed && restored;
}

[[nodiscard]] bool install_open_vtable_hook(
    std::uintptr_t base,
    std::uint32_t vtable_rva,
    std::uintptr_t hook,
    std::uintptr_t& original) noexcept {
    std::uintptr_t current = 0;
    if (!read_value(base + vtable_rva + widget_open_vtable_offset, current)) {
        return false;
    }
    if (current == hook) {
        return original != 0;
    }
    if (original != 0 || !native_memory::has_access(current, 1U, false, true)) {
        return false;
    }
    original = current;
    if (replace_open_vtable_slot(base, vtable_rva, current, hook)) {
        return true;
    }
    (void)replace_open_vtable_slot(base, vtable_rva, hook, current);
    original = 0;
    return false;
}

void restore_open_vtable_hook(
    std::uintptr_t base,
    std::uint32_t vtable_rva,
    std::uintptr_t hook,
    std::uintptr_t& original) noexcept {
    if (original != 0) {
        (void)replace_open_vtable_slot(base, vtable_rva, hook, original);
        original = 0;
    }
}

[[nodiscard]] bool copy_delphi_string(
    const char* source,
    std::array<char, maximum_upgrade_packet_size>& destination,
    std::size_t& length) noexcept {
    length = 0;
    if (source == nullptr) {
        return false;
    }
    __try {
        const std::int32_t signed_length = *(reinterpret_cast<const std::int32_t*>(source) - 1);
        if (signed_length <= 0 || static_cast<std::size_t>(signed_length) >= destination.size()) {
            return false;
        }
        length = static_cast<std::size_t>(signed_length);
        std::memcpy(destination.data(), source, length);
        destination[length] = '\0';
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        length = 0;
        return false;
    }
}

[[nodiscard]] const booster_material* material_for(
    int kind,
    std::uint8_t level) noexcept {
    // Equipment +0x64 contains the wopen data argument, not the outgoing
    // up_gr packet type. Eligibility follows the validated widget kind while
    // the packet rewriter independently validates the actual outgoing type.
    if (kind == 1 && level >= 2U && level <= 9U) {
        return &equipment_materials[level - 2U];
    }
    if (kind == 2 && level >= 3U && level <= 14U) {
        return &specialist_materials[level - 3U];
    }
    return nullptr;
}

extern "C" char* __cdecl arcane_prepare_upgrade_packet(const char* packet) noexcept {
    if (!feature_enabled(ipc::feature_id::upgrade_booster)) {
        return nullptr;
    }
    std::array<char, maximum_upgrade_packet_size> input{};
    std::size_t input_size = 0;
    if (!copy_delphi_string(packet, input, input_size)) {
        return nullptr;
    }
    const std::string_view raw(input.data(), input_size);
    if (!upgrade_packet_rewriter::supported(raw)) {
        ::SecureZeroMemory(input.data(), input.size());
        return nullptr;
    }

    // The click handler only arms this one-shot after validating the current
    // upgrade window, selection, material, and busy state.  Do not gate the
    // already-armed request on the render flag again: the stock client changes
    // its upgrade controls while dispatching up_gr, so the UI sync can clear
    // that flag before this send hook runs and silently turn Data6 back to 0.
    const bool enabled = ::InterlockedExchange(&booster_enabled, 0) != 0;
    ::InterlockedExchange(&rendered_button_active, 0);
    rewritten_upgrade_packet rewritten{};
    if (!upgrade_packet_rewriter::rewrite(raw, enabled, rewritten) || !rewritten.changed) {
        ::SecureZeroMemory(input.data(), input.size());
        return nullptr;
    }

    char* result = nullptr;
    char** destination = &result;
    const char* source = rewritten.bytes.data();
    const std::uint32_t byte_count = static_cast<std::uint32_t>(rewritten.size);
    const std::uintptr_t string_function = arcane_upgrade_ansi_from_pchar_len;
    __try {
        __asm {
            mov eax, destination
            mov edx, source
            mov ecx, byte_count
            call string_function
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        result = nullptr;
    }
    ::SecureZeroMemory(input.data(), input.size());
    ::SecureZeroMemory(rewritten.bytes.data(), rewritten.bytes.size());
    return result;
}

extern "C" __declspec(naked) void arcane_upgrade_packet_send_hook() {
    __asm {
        push ebx
        xor ebx, ebx
        pushad
        pushfd

        mov eax, dword ptr [esp + 24]
        push eax
        call arcane_prepare_upgrade_packet
        add esp, 4
        test eax, eax
        jz send_packet
        mov dword ptr [esp + 24], eax
        mov dword ptr [esp + 20], eax

    send_packet:
        popfd
        popad
        call dword ptr [arcane_upgrade_original_send]

        push eax
        test ebx, ebx
        jz release_done
        push ebx
        mov eax, esp
        call dword ptr [arcane_upgrade_ansi_clear]
        add esp, 4

    release_done:
        pop eax
        pop ebx
        ret
    }
}

[[nodiscard]] bool read_selected_upgrade(
    std::uintptr_t widget,
    int kind,
    selected_upgrade& output) noexcept {
    output = {};
    const std::uintptr_t selected_slot_offset =
        kind == 2 ? card_selected_slot_offset : equipment_selected_slot_offset;
    const std::uintptr_t busy_offset = kind == 2 ? card_busy_offset : equipment_busy_offset;
    std::uintptr_t selected_slot = 0;
    std::uint8_t busy = 1;
    if (!read_value(widget + selected_slot_offset, selected_slot) ||
        !read_value(widget + busy_offset, busy)) {
        return false;
    }
    output.busy = busy != 0;
    output.window_data = kind == 2 ? 9U : 0U;
    if (kind != 2 &&
        !read_value(widget + equipment_window_data_offset, output.window_data)) {
        return false;
    }
    if (selected_slot == 0 || !stock_widget_view(selected_slot).live()) {
        return true;
    }
    std::uintptr_t selected_state = 0;
    if (!read_value(selected_slot + quick_slot_state_offset, selected_state)) {
        return false;
    }
    if ((kind == 1 && selected_state != widget + equipment_selected_state_offset) ||
        !native_memory::has_access(selected_state, 0x40U, true)) {
        return true;
    }
    output.has_selection = true;
    std::uint32_t identity_a = 0;
    std::uint32_t identity_b = 0;
    std::uint32_t identity_c = 0;
    if (!read_value(selected_state + selected_level_offset, output.level) ||
        !read_value(selected_state + selected_identity_a_offset, identity_a) ||
        !read_value(selected_state + selected_identity_b_offset, identity_b) ||
        !read_value(selected_state + selected_identity_c_offset, identity_c)) {
        return false;
    }
    output.identity = identity_a ^ identity_b ^ (identity_c << 1U);
    output.material = material_for(kind, output.level);
    return true;
}

void set_record_text(ui::wire::widget_record& record, const char* value) noexcept {
    if (value == nullptr) {
        return;
    }
    (void)::strncpy_s(record.text.data(), record.text.size(), value, _TRUNCATE);
}

[[nodiscard]] ui::wire::widget_record make_record(
    std::uint32_t slot,
    std::uint32_t parent,
    ui::widget_kind kind,
    ui::bounds bounds,
    bool visible,
    bool enabled) noexcept {
    ui::wire::widget_record record{};
    record.id = {slot, 1U};
    record.parent = parent == 0 ? ui::widget_id{} : ui::widget_id{parent, 1U};
    record.kind = kind;
    record.flags = static_cast<std::uint16_t>(
        (visible ? ui::wire::widget_visible : 0U) |
        (enabled ? ui::wire::widget_enabled : 0U));
    record.rectangle = bounds;
    return record;
}

void set_child_bounds(
    std::uintptr_t widget,
    std::uintptr_t offset,
    const stock_widget_border& bounds) noexcept {
    std::uintptr_t child = 0;
    std::uintptr_t parent = 0;
    if (read_value(widget + offset, child) && child != 0 &&
        stock_widget_view(child).parent(parent) && parent == widget) {
        (void)stock_widget_view(child).set_border(bounds);
    }
}

[[nodiscard]] bool read_child_bounds(
    std::uintptr_t widget,
    std::uintptr_t offset,
    stock_widget_border& output) noexcept {
    output = {};
    std::uintptr_t child = 0;
    std::uintptr_t parent = 0;
    return read_value(widget + offset, child) && child != 0 &&
        stock_widget_view(child).parent(parent) && parent == widget &&
        stock_widget_view(child).border(output);
}

void restore_equipment_layout() noexcept {
    if (equipment_layout.widget == 0 || !equipment_layout.expanded) {
        return;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base != 0 && widget_kind(base, equipment_layout.widget) == 1) {
        stock_widget_border current{};
        if (equipment_layout.window_captured &&
            stock_widget_view(equipment_layout.widget).border(current)) {
            (void)tnt_native::set_bounds(
                base,
                equipment_layout.widget,
                {
                    current.left,
                    current.top,
                    equipment_layout.window.width(),
                    equipment_layout.window.height(),
                });
        }
        if (equipment_layout.button_captured) {
            set_child_bounds(
                equipment_layout.widget,
                equipment_stock_button_offset,
                equipment_layout.button);
        }
    }
    equipment_layout.expanded = false;
}

void capture_equipment_layout(std::uintptr_t widget) noexcept {
    restore_equipment_layout();
    equipment_layout = {};
    equipment_layout.widget = widget;
    equipment_layout.window_captured =
        stock_widget_view(widget).border(equipment_layout.window);
    equipment_layout.button_captured = read_child_bounds(
        widget,
        equipment_stock_button_offset,
        equipment_layout.button);
}

void reflow_card_controls(std::uintptr_t widget) noexcept {
    set_child_bounds(widget, 0xC8U, {7, 5, 337, 22});
    set_child_bounds(widget, 0xCCU, {339, 3, 359, 23});
    set_child_bounds(widget, 0xD0U, {358, 3, 378, 23});
    set_child_bounds(widget, 0xD8U, {170, 40, 212, 82});
    set_child_bounds(widget, 0xDCU, {145, 87, 235, 104});
    set_child_bounds(widget, 0xE0U, {230, 36, 372, 51});
    set_child_bounds(widget, 0xE4U, {230, 53, 372, 68});
    set_child_bounds(widget, 0xE8U, {230, 70, 372, 85});
    set_child_bounds(widget, 0xECU, {180, 113, 201, 134});
    for (std::size_t index = 0; index < 4U; ++index) {
        const std::int16_t slot_left = static_cast<std::int16_t>(68 + index * 67U);
        const std::int16_t label_left = static_cast<std::int16_t>(54 + index * 68U);
        set_child_bounds(widget, 0xF0U + index * sizeof(std::uintptr_t),
            {slot_left, 149, static_cast<std::int16_t>(slot_left + 42), 191});
        set_child_bounds(widget, 0x104U + index * sizeof(std::uintptr_t),
            {label_left, 193, static_cast<std::int16_t>(label_left + 68), 208});
        set_child_bounds(widget, 0x114U + index * sizeof(std::uintptr_t),
            {label_left, 210, static_cast<std::int16_t>(label_left + 68), 225});
    }
}

[[nodiscard]] bool set_widget_height(
    std::uintptr_t widget,
    int kind,
    bool show_optional) noexcept {
    stock_widget_border current{};
    if (!stock_widget_view(widget).border(current)) {
        return false;
    }
    const bool captured_equipment =
        kind == 1 && equipment_layout.widget == widget &&
        equipment_layout.window_captured;
    const std::int32_t width = kind == 2
        ? 380
        : captured_equipment ? equipment_layout.window.width() : current.width();
    const std::int32_t height = kind == 2
        ? 385
        : show_optional ? 420
        : captured_equipment ? equipment_layout.window.height() : current.height();
    if (width <= 0 || height <= 0) {
        return false;
    }

    // The form itself must go through the client's bounds setter. A raw write to
    // +0x10/+0x14 moves ordinary children, but leaves the window frame's cached
    // geometry at its stock size.
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    const bool updated = tnt_native::set_bounds(
        base,
        widget,
        {current.left, current.top, width, height});
    if (kind == 1) {
        equipment_layout.expanded = updated && show_optional;
    }
    return updated;
}

void local_upgrade_action(std::uint32_t action, std::uint32_t) noexcept {
    const int kind = action == toggle_card_action ? 2 :
        action == toggle_equipment_action ? 1 : 0;
    if (kind == 0 || ::InterlockedCompareExchange(&active_widget_kind, 0, 0) != kind ||
        ::InterlockedCompareExchange(&rendered_button_active, 0, 0) == 0) {
        return;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    embedded_tree_state& state = kind == 2 ? card_tree : equipment_tree;
    const native_widget_node& panel = state.nodes[0];
    const native_widget_node& button = state.nodes[5];
    bool visible = false;
    selected_upgrade selected{};
    if (base == 0 || widget_kind(base, state.parent_lease) != kind || panel.object == 0 ||
        button.object == 0 || panel.parent != state.parent_lease || button.parent != panel.object ||
        !stock_widget_view(state.parent_lease).visible(visible) || !visible ||
        !read_selected_upgrade(state.parent_lease, kind, selected) ||
        selected.material == nullptr || selected.busy) {
        ::InterlockedExchange(&rendered_button_active, 0);
        return;
    }
    const LONG current = ::InterlockedCompareExchange(&booster_enabled, 0, 0);
    ::InterlockedExchange(&booster_enabled, current == 0 ? 1 : 0);
}

[[nodiscard]] bool render_embedded_tree(
    std::uintptr_t widget,
    int kind,
    const selected_upgrade& selected) noexcept {
    const bool available = selected.material != nullptr;
    const bool enabled = ::InterlockedCompareExchange(&booster_enabled, 0, 0) != 0;
    const bool interactive = available && !selected.busy;
    const bool show_optional = kind == 2 || available;
    std::array<ui::wire::widget_record, embedded_node_capacity> records{};
    const ui::bounds panel_bounds = kind == 2
        ? ui::bounds{8, 258, 364, 75}
        : ui::bounds{17, 273, 377, 72};
    records[0] = make_record(
        1, 0, ui::widget_kind::panel, panel_bounds, show_optional, show_optional);
    records[0].visual_style = static_cast<std::uint32_t>(ui::panel_skin::body);
    records[0].color = booster_panel_tint;
    records[1] = make_record(2, 1, ui::widget_kind::icon_slot,
        {10, 18, 34, 34}, available, false);
    records[1].resource_id = available ? selected.material->item_vnum : 2177U;
    records[1].amount = available ? selected.material->amount : 1U;
    records[2] = make_record(3, 1, ui::widget_kind::label,
        {55, 7, kind == 2 ? 205 : 225, 17}, show_optional, false);
    records[2].color = booster_title_color;
    set_record_text(records[2], "Optional booster");

    char detail[96]{};
    if (available) {
        (void)::sprintf_s(detail, "%lu x %s",
            static_cast<unsigned long>(selected.material->amount), selected.material->name);
    } else if (!selected.has_selection) {
        (void)::strcpy_s(detail, "Select an upgrade item");
    } else {
        (void)::strcpy_s(detail, kind == 2 ? "Available: +3 to +14" : "Available: +2 to +9");
    }
    records[3] = make_record(4, 1, ui::widget_kind::label,
        {55, 26, kind == 2 ? 205 : 225, 17}, show_optional, false);
    records[3].color = booster_detail_color;
    set_record_text(records[3], detail);
    records[4] = make_record(5, 1, ui::widget_kind::label,
        {55, 45, kind == 2 ? 205 : 225, 17}, show_optional, false);
    records[4].color = booster_accent_color;
    set_record_text(
        records[4],
        available ? "Success chance x1.30" :
            !selected.has_selection ? "Optional material" : "No booster at this level");
    records[5] = make_record(6, 1, ui::widget_kind::text_button,
        {kind == 2 ? 280 : 287, 20, 80, 30}, show_optional, interactive);
    records[5].action = kind == 2 ? toggle_card_action : toggle_equipment_action;
    records[5].visual_style = static_cast<std::uint32_t>(
        !available ? ui::button_skin::upgrade_booster_disabled :
            enabled ? ui::button_skin::upgrade_booster_active :
                ui::button_skin::upgrade_booster_idle);
    set_record_text(records[5], !available ? "LOCKED" : enabled ? "ACTIVE" : "USE");

    std::size_t count = 6U;
    if (kind == 2) {
        records[6] = make_record(7, 0, ui::widget_kind::label,
            {230, 87, 142, 17}, true, false);
        records[6].color = booster_info_color;
        set_record_text(records[6], "Possible boost: +30%");
        count = 7U;
    }

    embedded_tree_state& state = kind == 2 ? card_tree : equipment_tree;
    if (!commit_tnt_tree_under(
            ipc::feature_id::upgrade_booster,
            widget,
            records.data(),
            count,
            state.nodes.data(),
            state.nodes.size(),
            state.parent_lease,
            local_upgrade_action)) {
        return false;
    }

    if (kind == 2) {
        set_child_bounds(
            widget,
            card_stock_button_offset,
            {128, 342, 252, 375});
    } else if (show_optional) {
        set_child_bounds(
            widget,
            equipment_stock_button_offset,
            {145, 376, 269, 409});
    } else if (equipment_layout.widget == widget &&
        equipment_layout.button_captured) {
        set_child_bounds(
            widget,
            equipment_stock_button_offset,
            equipment_layout.button);
    }
    ::InterlockedExchange(&rendered_button_active, interactive ? 1 : 0);
    ::InterlockedExchange(&active_widget_kind, kind);
    return true;
}

[[nodiscard]] bool sync_widget(std::uintptr_t widget, int kind) noexcept {
    selected_upgrade selected{};
    if (!read_selected_upgrade(widget, kind, selected)) {
        return false;
    }
    if (selection_window_data != selected.window_data || selection_level != selected.level ||
        selection_identity != selected.identity) {
        ::InterlockedExchange(&booster_enabled, 0);
        selection_window_data = selected.window_data;
        selection_level = selected.level;
        selection_identity = selected.identity;
    }
    if (selected.material == nullptr) {
        ::InterlockedExchange(&booster_enabled, 0);
    }
    if (kind == 2) {
        reflow_card_controls(widget);
        std::uintptr_t background = 0;
        std::uintptr_t parent = 0;
        if (read_value(widget + card_background_offset, background) && background != 0 &&
            stock_widget_view(background).parent(parent) && parent == widget) {
            (void)stock_widget_view(background).set_border({6, 28, 368, 248});
        }
    }
    const bool show_optional = kind == 2 || selected.material != nullptr;
    return set_widget_height(widget, kind, show_optional) &&
        render_embedded_tree(widget, kind, selected);
}

[[nodiscard]] bool scroll_selector_visible(std::uintptr_t base) noexcept;
void update_stock_bet_navigation(
    std::uintptr_t base,
    bool suppress) noexcept;

extern "C" void __stdcall arcane_capture_equipment_upgrade_origin(
    std::uintptr_t widget) noexcept {
    if (!feature_enabled(ipc::feature_id::upgrade_booster)) {
        return;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    equipment_opened_from_scroll =
        base != 0 && widget_kind(base, widget) == 1 &&
        scroll_selector_visible(base);
    if (equipment_opened_from_scroll) {
        scroll_selector_last_seen = ::GetTickCount64();
    }
}

extern "C" void __stdcall arcane_sync_upgrade_widget_open(
    std::uintptr_t widget) noexcept {
    if (!feature_enabled(ipc::feature_id::upgrade_booster)) {
        return;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    const int kind = base != 0 ? widget_kind(base, widget) : 0;
    if (kind == 1) {
        capture_equipment_layout(widget);
        const ULONGLONG now = ::GetTickCount64();
        const bool selector_was_recently_visible =
            scroll_selector_last_seen != 0 &&
            now - scroll_selector_last_seen <= 1500ULL;
        equipment_opened_from_scroll =
            equipment_opened_from_scroll || selector_was_recently_visible;
        if (base != 0 && equipment_opened_from_scroll) {
            update_stock_bet_navigation(base, true);
        }
    }
    if (kind != 0 && !sync_widget(widget, kind)) {
        ::InterlockedExchange(&rendered_button_active, 0);
    }
}

extern "C" __declspec(naked) void arcane_card_upgrade_open_hook() {
    __asm {
        push eax
        call dword ptr [arcane_card_upgrade_open_original]
        pop eax
        pushad
        pushfd
        push eax
        call arcane_sync_upgrade_widget_open
        popfd
        popad
        ret
    }
}

extern "C" __declspec(naked) void arcane_equipment_upgrade_open_hook() {
    __asm {
        pushad
        pushfd
        push eax
        call arcane_capture_equipment_upgrade_origin
        popfd
        popad

        push eax
        call dword ptr [arcane_equipment_upgrade_open_original]
        pop eax
        pushad
        pushfd
        push eax
        call arcane_sync_upgrade_widget_open
        popfd
        popad
        ret
    }
}

[[nodiscard]] bool scroll_selector_visible(std::uintptr_t base) noexcept {
    std::uintptr_t selector = 0;
    bool selector_visible = false;
    return native_memory::read_pointer(base + scroll_selector_global_rva, selector) &&
        valid_widget(
            base,
            selector,
            scroll_selector_global_rva,
            scroll_selector_vtable_rva,
            scroll_selector_required_size) &&
        stock_widget_view(selector).visible(selector_visible) &&
        selector_visible;
}

[[nodiscard]] bool find_stock_bet_navigation(
    std::uintptr_t base,
    std::uintptr_t& output_navigation,
    std::uintptr_t& output_button) noexcept {
    output_navigation = 0;
    output_button = 0;
    if (!native_memory::read_pointer(base + navigation_global_rva, output_navigation) ||
        !valid_widget(
            base,
            output_navigation,
            navigation_global_rva,
            navigation_vtable_rva,
            navigation_required_size)) {
        return false;
    }
    for (std::size_t index = 0; index < navigation_button_count; ++index) {
        std::uintptr_t candidate = 0;
        std::uintptr_t parent = 0;
        std::uint32_t menu_id = 0;
        const std::uintptr_t address = output_navigation + navigation_buttons_offset +
            index * sizeof(std::uintptr_t);
        if (!read_value(address, candidate) || candidate == 0 ||
            !stock_widget_view(candidate).parent(parent) || parent != output_navigation ||
            !read_value(candidate + navigation_menu_id_offset, menu_id) ||
            menu_id != navigation_bet_menu_id) {
            continue;
        }
        output_button = candidate;
        return true;
    }
    output_navigation = 0;
    return false;
}

void restore_stock_bet_navigation() noexcept {
    if (bet_navigation.captured && bet_navigation.suppressed &&
        stock_widget_view(bet_navigation.button).live(true)) {
        (void)stock_widget_view(bet_navigation.button).set_visible(
            bet_navigation.visible);
        (void)stock_widget_view(bet_navigation.button).set_handling_click(
            bet_navigation.handling_click);
    }
    bet_navigation = {};
}

void update_stock_bet_navigation(
    std::uintptr_t base,
    bool suppress) noexcept {
    std::uintptr_t navigation = 0;
    std::uintptr_t button = 0;
    if (!find_stock_bet_navigation(base, navigation, button)) {
        if (!suppress) {
            restore_stock_bet_navigation();
        }
        return;
    }
    if (bet_navigation.button != button ||
        bet_navigation.navigation != navigation) {
        restore_stock_bet_navigation();
        bet_navigation.navigation = navigation;
        bet_navigation.button = button;
        bet_navigation.captured =
            stock_widget_view(button).visible(bet_navigation.visible) &&
            stock_widget_view(button).handling_click(
                bet_navigation.handling_click);
    }
    if (!bet_navigation.captured) {
        return;
    }
    if (suppress) {
        (void)stock_widget_view(button).set_visible(false);
        (void)stock_widget_view(button).set_handling_click(false);
        bet_navigation.suppressed = true;
    } else {
        restore_stock_bet_navigation();
    }
}

} // namespace

bool install_upgrade_booster_hook() noexcept {
    const LONG current = ::InterlockedCompareExchange(&installation_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        ::InterlockedExchange(&installation_state, 0);
        return false;
    }
    const auto* from_pchar = reinterpret_cast<const std::byte*>(
        base + contracts::delphi::ansi_from_pchar_len.rva);
    const auto* clear = reinterpret_cast<const std::byte*>(
        base + contracts::delphi::ansi_clear.rva);
    if (!native_memory::has_access(
            reinterpret_cast<std::uintptr_t>(from_pchar),
            contracts::delphi::ansi_from_pchar_len.signature_size,
            false,
            true) ||
        !native_memory::has_access(
            reinterpret_cast<std::uintptr_t>(clear),
            contracts::delphi::ansi_clear.signature_size,
            false,
            true) ||
        std::memcmp(
            from_pchar,
            contracts::delphi::ansi_from_pchar_len.entry_signature.data(),
            contracts::delphi::ansi_from_pchar_len.signature_size) != 0 ||
        std::memcmp(
            clear,
            contracts::delphi::ansi_clear.entry_signature.data(),
            contracts::delphi::ansi_clear.signature_size) != 0) {
        ::InterlockedExchange(&installation_state, 0);
        return false;
    }

    if (!install_open_vtable_hook(
            base,
            card_vtable_rva,
            reinterpret_cast<std::uintptr_t>(arcane_card_upgrade_open_hook),
            arcane_card_upgrade_open_original)) {
        ::InterlockedExchange(&installation_state, 0);
        return false;
    }
    if (!install_open_vtable_hook(
            base,
            equipment_vtable_rva,
            reinterpret_cast<std::uintptr_t>(arcane_equipment_upgrade_open_hook),
            arcane_equipment_upgrade_open_original)) {
        restore_open_vtable_hook(
            base,
            card_vtable_rva,
            reinterpret_cast<std::uintptr_t>(arcane_card_upgrade_open_hook),
            arcane_card_upgrade_open_original);
        ::InterlockedExchange(&installation_state, 0);
        return false;
    }

    hooking::relative_call_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(base + send_callsite_rva);
    specification.hook = arcane_upgrade_packet_send_hook;
    specification.expected_original = base + packet_send_rva;
    specification.expected = send_callsite_signature;
    arcane_upgrade_original_send = base + packet_send_rva;
    arcane_upgrade_ansi_from_pchar_len =
        base + contracts::delphi::ansi_from_pchar_len.rva;
    arcane_upgrade_ansi_clear = base + contracts::delphi::ansi_clear.rva;
    std::uintptr_t original = 0;
    if (!hooking::install_relative_call(specification, original)) {
        restore_open_vtable_hook(
            base,
            equipment_vtable_rva,
            reinterpret_cast<std::uintptr_t>(arcane_equipment_upgrade_open_hook),
            arcane_equipment_upgrade_open_original);
        restore_open_vtable_hook(
            base,
            card_vtable_rva,
            reinterpret_cast<std::uintptr_t>(arcane_card_upgrade_open_hook),
            arcane_card_upgrade_open_original);
        arcane_upgrade_original_send = 0;
        arcane_upgrade_ansi_from_pchar_len = 0;
        arcane_upgrade_ansi_clear = 0;
        ::InterlockedExchange(&installation_state, 0);
        return false;
    }
    (void)original;
    ::InterlockedExchange(&installation_state, 2);
    return true;
}

void sync_upgrade_booster_ui() noexcept {
    if (!feature_enabled(ipc::feature_id::upgrade_booster)) {
        restore_stock_bet_navigation();
        restore_equipment_layout();
        ::InterlockedExchange(&rendered_button_active, 0);
        ::InterlockedExchange(&booster_enabled, 0);
        return;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return;
    }
    const bool selector_visible = scroll_selector_visible(base);
    if (selector_visible) {
        scroll_selector_last_seen = ::GetTickCount64();
    }
    for (const auto [global_rva, kind] :
        std::array<std::pair<std::uint32_t, int>, 2>{
            std::pair{card_global_rva, 2}, std::pair{equipment_global_rva, 1}}) {
        std::uintptr_t widget = 0;
        bool visible = false;
        if (native_memory::read_pointer(base + global_rva, widget) &&
            widget_kind(base, widget) == kind && stock_widget_view(widget).visible(visible) &&
            visible) {
            if (kind == 1) {
                std::uint32_t window_data = 0;
                if (read_value(
                        widget + equipment_window_data_offset,
                        window_data) &&
                    window_data != 0) {
                    equipment_opened_from_scroll = true;
                }
            }
            update_stock_bet_navigation(
                base,
                selector_visible || (kind == 1 && equipment_opened_from_scroll));
            if (!sync_widget(widget, kind)) {
                ::InterlockedExchange(&rendered_button_active, 0);
            }
            return;
        }
    }
    update_stock_bet_navigation(base, selector_visible);
    if (!selector_visible) {
        equipment_opened_from_scroll = false;
        restore_equipment_layout();
    }
    ::InterlockedExchange(&rendered_button_active, 0);
    ::InterlockedExchange(&booster_enabled, 0);
    ::InterlockedExchange(&active_widget_kind, 0);
}

void reset_upgrade_booster() noexcept {
    ::InterlockedExchange(&booster_enabled, 0);
    ::InterlockedExchange(&rendered_button_active, 0);
    ::InterlockedExchange(&active_widget_kind, 0);
    card_tree = {};
    equipment_tree = {};
    selection_identity = 0;
    selection_window_data = 0;
    selection_level = 0;
    equipment_layout = {};
    bet_navigation = {};
    scroll_selector_last_seen = 0;
    equipment_opened_from_scroll = false;
}

void notify_upgrade_booster_connection_closed() noexcept {
    ::InterlockedExchange(&booster_enabled, 0);
    ::InterlockedExchange(&rendered_button_active, 0);
    ::InterlockedExchange(&active_widget_kind, 0);
}

} // namespace arcane::agent
