#include "inventory_search.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include <arcane/contracts/inventory_search_contract.hpp>
#include <arcane/contracts/tnt_native_contract.hpp>
#include <arcane/ipc/protocol.hpp>
#include <arcane/ui/components.hpp>
#include <arcane/ui/wire.hpp>

#include "feature_gate.hpp"
#include "native_memory.hpp"
#include "stock_widget_view.hpp"
#include "tnt_item_slot.hpp"
#include "tnt_native_backend.hpp"

namespace arcane::agent {
namespace {

using namespace contracts::inventory_search;

constexpr std::size_t maximum_children = 128U;
constexpr std::size_t query_capacity = 48U;
constexpr std::uint32_t search_panel_tint = 0xFF102B3CU;
constexpr std::uint32_t placeholder_color = 0xFF91ADBCU;
constexpr std::uint32_t query_color = 0xFFF2FAFFU;
constexpr std::uint32_t clear_color = 0xFFCBE8F5U;
constexpr std::uint32_t empty_color = 0xFFB8CAD3U;

struct embedded_controls final {
    std::array<native_widget_node, 4> nodes{};
    std::uintptr_t parent_lease = 0;
};

struct filtered_slot final {
    std::uintptr_t widget = 0;
    bool visible = true;
    bool interactive = true;
};

embedded_controls controls{};
std::array<filtered_slot, maximum_slots> filtered_slots{};
std::size_t filtered_slot_count = 0;
std::array<char, query_capacity> query{};
std::size_t query_length = 0;
bool editing = false;
bool inventory_was_visible = false;
std::uint32_t match_count = 0;
static_assert(inventory_search_message_requires_widget_lookup(WM_LBUTTONDOWN, false));
static_assert(!inventory_search_message_requires_widget_lookup(WM_KEYDOWN, false));
static_assert(inventory_search_message_requires_widget_lookup(WM_KEYDOWN, true));
static_assert(!inventory_search_message_requires_widget_lookup(WM_MOUSEMOVE, true));
static_assert(!inventory_search_message_requires_widget_lookup(WM_TIMER, true));


[[nodiscard]] bool read_pointer(
    std::uintptr_t address,
    std::uintptr_t& output) noexcept {
    return native_memory::read_pointer(address, output);
}

[[nodiscard]] bool static_contract_valid(std::uintptr_t base) noexcept {
    std::uintptr_t root_class = 0;
    std::uintptr_t slot_class = 0;
    return base != 0 &&
        native_memory::has_access(
            base + root_global_rva, sizeof(std::uintptr_t), false) &&
        read_pointer(base + root_class_pointer_rva, root_class) &&
        root_class == base + root_vtable_rva &&
        read_pointer(base + contracts::tnt::icon_slot_class_rva, slot_class) &&
        slot_class == base + item_slot_vtable_rva;
}

[[nodiscard]] bool exact_widget(
    std::uintptr_t base,
    std::uintptr_t widget,
    std::uint32_t vtable_rva,
    std::size_t required_size) noexcept {
    std::uintptr_t vtable = 0;
    return widget != 0 &&
        native_memory::has_access(widget, required_size, true) &&
        read_pointer(widget, vtable) && vtable == base + vtable_rva;
}

[[nodiscard]] bool resolve_inventory(
    std::uintptr_t base,
    std::uintptr_t& root) noexcept {
    root = 0;
    return static_contract_valid(base) &&
        read_pointer(base + root_global_rva, root) &&
        exact_widget(base, root, root_vtable_rva, root_required_size);
}

[[nodiscard]] bool is_grid_slot(
    const stock_widget_border& bounds) noexcept {
    if (bounds.width() != slot_width || bounds.height() != slot_height ||
        bounds.left < grid_left || bounds.top < grid_top) {
        return false;
    }
    const std::int32_t column_delta = bounds.left - grid_left;
    const std::int32_t row_delta = bounds.top - grid_top;
    if (column_delta % grid_column_stride != 0 ||
        row_delta % grid_row_stride != 0) {
        return false;
    }
    const std::int32_t column = column_delta / grid_column_stride;
    const std::int32_t row = row_delta / grid_row_stride;
    return column >= 0 && column < grid_columns && row >= 0 && row < grid_rows;
}

[[nodiscard]] std::size_t collect_slots(
    std::uintptr_t base,
    std::uintptr_t root,
    std::array<std::uintptr_t, maximum_slots>& output) noexcept {
    output.fill(0);
    std::array<std::uintptr_t, maximum_children> children{};
    std::size_t child_count = 0;
    if (!stock_widget_view(root).children(children, child_count)) {
        return 0;
    }

    std::size_t count = 0;
    for (std::size_t index = 0;
         index < child_count && count < output.size();
         ++index) {
        const std::uintptr_t child = children[index];
        stock_widget_border bounds{};
        std::uintptr_t parent = 0;
        if (exact_widget(
                base, child, item_slot_vtable_rva, item_slot_required_size) &&
            stock_widget_view(child).parent(parent) && parent == root &&
            stock_widget_view(child).border(bounds) && is_grid_slot(bounds)) {
            output[count++] = child;
        }
    }
    return count;
}

[[nodiscard]] filtered_slot baseline_for(std::uintptr_t slot) noexcept {
    for (std::size_t index = 0; index < filtered_slot_count; ++index) {
        if (filtered_slots[index].widget == slot) {
            return filtered_slots[index];
        }
    }
    filtered_slot result{};
    result.widget = slot;
    (void)stock_widget_view(slot).visible(result.visible);
    (void)stock_widget_view(slot).handling_click(result.interactive);
    return result;
}

void restore_filtered_slots() noexcept {
    for (std::size_t index = 0; index < filtered_slot_count; ++index) {
        const filtered_slot& slot = filtered_slots[index];
        if (stock_widget_view(slot.widget).live(true)) {
            (void)stock_widget_view(slot.widget).set_visible(slot.visible);
            (void)stock_widget_view(slot.widget).set_handling_click(slot.interactive);
        }
    }
    filtered_slots.fill({});
    filtered_slot_count = 0;
    match_count = 0;
}

[[nodiscard]] bool read_item_data(
    std::uintptr_t slot,
    std::uintptr_t& item_data) noexcept {
    item_data = 0;
    std::uintptr_t slot_data = 0;
    if (!read_pointer(slot + slot_data_offset, slot_data) ||
        !native_memory::has_access(slot_data, slot_data_required_size, false) ||
        !read_pointer(slot_data + slot_item_data_offset, item_data) ||
        !native_memory::has_access(item_data, item_data_required_size, false)) {
        return false;
    }
    std::uint32_t packed_vnum = 0;
    __try {
        packed_vnum = *reinterpret_cast<const std::uint32_t*>(
            item_data + item_vnum_offset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    const std::uint16_t vnum =
        static_cast<std::uint16_t>(packed_vnum & 0xFFFFU);
    return vnum != 0U && vnum != 0xFFFFU;
}

void lower_in_place(char* value, std::size_t length) noexcept {
    if (value != nullptr && length != 0 &&
        length <= static_cast<std::size_t>(MAXDWORD)) {
        (void)::CharLowerBuffA(value, static_cast<DWORD>(length));
    }
}

[[nodiscard]] bool item_matches(
    std::uintptr_t slot) noexcept {
    std::uintptr_t item_data = 0;
    std::array<char, 160> item_name{};
    std::array<char, query_capacity> folded_query = query;
    if (!read_item_data(slot, item_data) ||
        !resolve_tnt_item_name_from_data(
            item_data, item_name.data(), item_name.size())) {
        return false;
    }
    // Search only the stock localized item-name pointer at item-data +0x38.
    // No description field participates in the match.
    const std::size_t name_length = ::strnlen_s(item_name.data(), item_name.size());
    if (name_length == 0 || name_length >= item_name.size()) {
        return false;
    }
    lower_in_place(item_name.data(), name_length);
    lower_in_place(folded_query.data(), query_length);
    return std::strstr(item_name.data(), folded_query.data()) != nullptr;
}

void apply_filter(
    std::uintptr_t base,
    std::uintptr_t root) noexcept {
    if (query_length == 0) {
        restore_filtered_slots();
        return;
    }

    std::array<std::uintptr_t, maximum_slots> slots{};
    const std::size_t slot_count = collect_slots(base, root, slots);
    std::array<filtered_slot, maximum_slots> next{};
    std::size_t next_count = 0;
    std::uint32_t matches = 0;
    for (std::size_t index = 0; index < slot_count; ++index) {
        const std::uintptr_t widget = slots[index];
        const filtered_slot baseline = baseline_for(widget);
        const bool matches_query = item_matches(widget);
        next[next_count++] = baseline;
        matches += matches_query ? 1U : 0U;
        (void)stock_widget_view(widget).set_visible(
            baseline.visible && matches_query);
        (void)stock_widget_view(widget).set_handling_click(
            baseline.interactive && matches_query);
    }

    // Restore a previous widget that is no longer one of the stock grid's
    // current children before dropping our non-owning lease to it.
    for (std::size_t old_index = 0; old_index < filtered_slot_count; ++old_index) {
        const filtered_slot& old = filtered_slots[old_index];
        const bool still_present = std::any_of(
            next.begin(), next.begin() + next_count,
            [old](const filtered_slot& current) {
                return current.widget == old.widget;
            });
        if (!still_present && stock_widget_view(old.widget).live(true)) {
            (void)stock_widget_view(old.widget).set_visible(old.visible);
            (void)stock_widget_view(old.widget).set_handling_click(old.interactive);
        }
    }
    filtered_slots = next;
    filtered_slot_count = next_count;
    match_count = matches;
}

void set_record_text(ui::wire::widget_record& record, const char* text) noexcept {
    if (text != nullptr) {
        (void)::strncpy_s(record.text.data(), record.text.size(), text, _TRUNCATE);
    }
}

[[nodiscard]] bool render_search(
    std::uintptr_t root,
    bool inventory_visible) noexcept {
    std::array<ui::wire::widget_record, 4> records{};
    for (std::size_t index = 0; index < records.size(); ++index) {
        records[index].id = {
            static_cast<std::uint32_t>(index + 1U), 1U};
    }

    records[0].kind = ui::widget_kind::panel;
    records[0].flags = ui::wire::widget_visible;
    records[0].rectangle = {
        search_left, search_top, search_width, search_height};
    records[0].visual_style = static_cast<std::uint32_t>(ui::panel_skin::body);
    records[0].color = search_panel_tint;

    records[1].parent = records[0].id;
    records[1].kind = ui::widget_kind::label;
    records[1].flags = ui::wire::widget_visible;
    records[1].rectangle = {7, 3, clear_left - 12, 16};
    records[1].color = editing || query_length != 0
        ? query_color
        : placeholder_color;
    if (editing) {
        std::array<char, query_capacity + 2U> text{};
        (void)::sprintf_s(text.data(), text.size(), "%s|", query.data());
        set_record_text(records[1], text.data());
    } else if (query_length == 0) {
        set_record_text(records[1], "Search inventory...");
    } else {
        set_record_text(records[1], query.data());
    }

    records[2].parent = records[0].id;
    records[2].kind = ui::widget_kind::label;
    records[2].flags = query_length != 0 ? ui::wire::widget_visible : 0U;
    records[2].rectangle = {clear_left, 3, 16, 16};
    records[2].color = clear_color;
    set_record_text(records[2], "x");

    records[3].kind = ui::widget_kind::label;
    records[3].flags = inventory_visible && query_length != 0 && match_count == 0
        ? ui::wire::widget_visible
        : 0U;
    records[3].rectangle = {70, 246, 190, 18};
    records[3].color = empty_color;
    set_record_text(records[3], "No matching items");

    return commit_tnt_tree_under(
        ipc::feature_id::inventory_search,
        root,
        records.data(),
        records.size(),
        controls.nodes.data(),
        controls.nodes.size(),
        controls.parent_lease);
}

void clear_query() noexcept {
    query.fill('\0');
    query_length = 0;
    restore_filtered_slots();
}

[[nodiscard]] bool point_in_search(
    const MSG& message,
    std::uintptr_t root,
    bool& clear_hit) noexcept {
    stock_widget_border root_bounds{};
    if (!stock_widget_view(root).border(root_bounds)) {
        return false;
    }
    const std::int32_t x = static_cast<std::int16_t>(LOWORD(message.lParam));
    const std::int32_t y = static_cast<std::int16_t>(HIWORD(message.lParam));
    const std::int32_t local_x = x - root_bounds.left;
    const std::int32_t local_y = y - root_bounds.top;
    clear_hit = local_x >= search_left + clear_left &&
        local_x < search_left + search_width &&
        local_y >= search_top && local_y < search_top + search_height;
    return local_x >= search_left && local_x < search_left + search_width &&
        local_y >= search_top && local_y < search_top + search_height;
}

[[nodiscard]] bool append_character(wchar_t character) noexcept {
    if (character < L' ' || character == 0x7F ||
        query_length + 1U >= query.size()) {
        return false;
    }
    std::array<char, 4> encoded{};
    const int encoded_length = ::WideCharToMultiByte(
        CP_ACP, 0, &character, 1, encoded.data(),
        static_cast<int>(encoded.size()), nullptr, nullptr);
    if (encoded_length <= 0 ||
        query_length + static_cast<std::size_t>(encoded_length) >= query.size()) {
        return false;
    }
    std::memcpy(
        query.data() + query_length, encoded.data(),
        static_cast<std::size_t>(encoded_length));
    query_length += static_cast<std::size_t>(encoded_length);
    query[query_length] = '\0';
    return true;
}

} // namespace

bool initialize_inventory_search() noexcept {
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    return static_contract_valid(base);
}

void sync_inventory_search_ui() noexcept {
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    std::uintptr_t root = 0;
    if (!feature_enabled(ipc::feature_id::inventory_search) ||
        !resolve_inventory(base, root)) {
        restore_filtered_slots();
        release_tnt_tree(
            controls.nodes.data(), controls.nodes.size(), controls.parent_lease);
        editing = false;
        inventory_was_visible = false;
        clear_query();
        return;
    }

    if (controls.parent_lease != 0 && controls.parent_lease != root) {
        restore_filtered_slots();
        clear_query();
        editing = false;
    }

    bool visible = false;
    if (!stock_widget_view(root).visible(visible)) {
        visible = false;
    }
    if (!visible && inventory_was_visible) {
        clear_query();
        editing = false;
    }
    inventory_was_visible = visible;

    apply_filter(base, root);
    if (!render_search(root, visible)) {
        restore_filtered_slots();
        release_tnt_tree(
            controls.nodes.data(), controls.nodes.size(), controls.parent_lease);
    }
}

bool handle_inventory_search_message(const MSG& message) noexcept {
    if (!inventory_search_message_requires_widget_lookup(message.message, editing)) {
        return false;
    }

    if (!feature_enabled(ipc::feature_id::inventory_search)) {
        return false;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    std::uintptr_t root = 0;
    bool visible = false;
    if (!resolve_inventory(base, root) || controls.parent_lease != root ||
        !stock_widget_view(root).visible(visible) || !visible) {
        editing = false;
        return false;
    }

    if (message.message == WM_LBUTTONDOWN) {
        bool clear_hit = false;
        if (point_in_search(message, root, clear_hit)) {
            editing = true;
            if (clear_hit && query_length != 0) {
                clear_query();
            }
            sync_inventory_search_ui();
            return true;
        }
        editing = false;
        sync_inventory_search_ui();
        return false;
    }

    if (!editing) {
        return false;
    }
    if (message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN) {
        if (message.wParam == VK_ESCAPE) {
            clear_query();
            editing = false;
            sync_inventory_search_ui();
            return true;
        }
        if (message.wParam == VK_BACK) {
            if (query_length != 0) {
                const char* previous = ::CharPrevA(
                    query.data(), query.data() + query_length);
                query_length = static_cast<std::size_t>(previous - query.data());
                query[query_length] = '\0';
            }
            sync_inventory_search_ui();
            return true;
        }
        if (message.wParam == VK_DELETE) {
            clear_query();
            sync_inventory_search_ui();
            return true;
        }
        if (message.wParam == VK_RETURN || message.wParam == VK_TAB) {
            editing = false;
            sync_inventory_search_ui();
            return true;
        }
        if ((::GetKeyState(VK_CONTROL) & 0x8000) != 0 ||
            (message.message == WM_SYSKEYDOWN &&
                (::GetKeyState(VK_MENU) & 0x8000) != 0)) {
            return true;
        }
        std::array<BYTE, 256> keyboard_state{};
        std::array<wchar_t, 4> translated{};
        if (::GetKeyboardState(keyboard_state.data()) != FALSE) {
            const UINT scan_code = static_cast<UINT>(
                (static_cast<std::uintptr_t>(message.lParam) >> 16U) & 0xFFU);
            const int translated_count = ::ToUnicode(
                static_cast<UINT>(message.wParam), scan_code,
                keyboard_state.data(), translated.data(),
                static_cast<int>(translated.size()), 0);
            if (translated_count > 0) {
                for (int index = 0; index < translated_count; ++index) {
                    (void)append_character(translated[static_cast<std::size_t>(index)]);
                }
                sync_inventory_search_ui();
            }
        }
        // Do not let inventory hotkeys or character movement react while the
        // search field owns keyboard focus.
        return true;
    }
    if (message.message == WM_KEYUP || message.message == WM_SYSKEYUP) {
        return true;
    }
    if (message.message == WM_CHAR || message.message == WM_SYSCHAR) {
        const wchar_t character = static_cast<wchar_t>(message.wParam);
        if (character >= L' ') {
            (void)append_character(character);
            sync_inventory_search_ui();
        }
        return true;
    }
    return false;
}

void reset_inventory_search() noexcept {
    controls = {};
    filtered_slots.fill({});
    filtered_slot_count = 0;
    query.fill('\0');
    query_length = 0;
    editing = false;
    inventory_was_visible = false;
    match_count = 0;
}

} // namespace arcane::agent
