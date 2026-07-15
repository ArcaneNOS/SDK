#include "title_favorite.hpp"

#include <Windows.h>

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>
#include <type_traits>

#include <arcane/contracts/title_favorite_contract.hpp>
#include <arcane/contracts/tnt_native_contract.hpp>
#include <arcane/ipc/protocol.hpp>
#include <arcane/ui/wire.hpp>

#include "client_packet_sender.hpp"
#include "feature_gate.hpp"
#include "hooking/relative_call.hpp"
#include "native_memory.hpp"
#include "native_state_sampler.hpp"
#include "stock_widget_view.hpp"
#include "tnt_native_backend.hpp"

namespace arcane::agent {

void sync_title_favorite_ui_impl(bool allow_hidden) noexcept;

namespace {

using namespace contracts::title_favorite;

constexpr std::size_t control_count = visible_row_count + 1U;
constexpr std::uint32_t row_action_first = 0x0410U;

constexpr std::int32_t favorite_column_left = 0x49;
constexpr std::int32_t header_top = 0x1F;
constexpr std::int32_t row_top = 0x39;
constexpr std::int32_t row_height = 0x18;
constexpr std::int32_t control_size = 0x0F;
constexpr std::uint32_t favorite_icon_sheet = 0x5F000108U;
constexpr ui::sprite_rect favorite_icon{490, 454, 15, 15};

struct title_list_view final {
    std::uintptr_t list = 0;
    std::uintptr_t items = 0;
    std::uint32_t count = 0;
    std::uint32_t capacity = 0;
};

struct local_favorite_cache final {
    std::array<std::int32_t, title_capacity> ids{};
    std::array<std::uint8_t, title_capacity> values{};
    std::size_t count = 0;
};

struct embedded_controls final {
    std::array<native_widget_node, control_count> nodes{};
    std::uintptr_t parent_lease = 0;
};

alignas(4) volatile LONG sync_running = 0;
alignas(4) volatile LONG reset_epoch = 0;
alignas(4) volatile LONG refresh_hook_state = 0;

extern "C" {
std::uintptr_t arcane_title_refresh_original = 0;
}

extern "C" void __cdecl arcane_prepare_title_refresh(
    std::uintptr_t title_window) noexcept;

extern "C" void __cdecl arcane_sync_title_after_refresh() noexcept {
    sync_title_favorite_ui_impl(true);
}

extern "C" __declspec(naked) void arcane_title_refresh_probe() {
    __asm {
        pushad
        pushfd
        push eax
        call arcane_prepare_title_refresh
        add esp, 4
        popfd
        popad

        call dword ptr [arcane_title_refresh_original]
        pushfd
        pushad
        call arcane_sync_title_after_refresh
        popad
        popfd
        ret
    }
}

// The remaining state is only accessed by the stock UI thread. The connection
// hook signals reset_epoch instead of touching these objects from its thread.
embedded_controls controls{};
local_favorite_cache favorite_cache{};
std::int32_t scoped_character_id = 0;
LONG applied_reset_epoch = 0;
std::uintptr_t layout_owner = 0;
bool layout_extended = false;
bool order_dirty = true;
bool checkbox_resync_pending = false;
std::uint64_t list_signature = 0;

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

[[nodiscard]] bool expected_class(
    std::uintptr_t base,
    std::uint32_t class_rva,
    std::uintptr_t object,
    std::size_t required_size) noexcept {
    std::uintptr_t expected = 0;
    std::uintptr_t actual = 0;
    return object != 0 && native_memory::has_access(object, required_size, true) &&
        native_memory::read_pointer(base + class_rva, expected) &&
        native_memory::read_pointer(object, actual) && actual == expected;
}

[[nodiscard]] std::uintptr_t resolve_title_window(std::uintptr_t base) noexcept {
    std::uintptr_t manager = 0;
    if (!native_memory::read_pointer(base + ui_manager_global_rva, manager) ||
        !expected_class(base, ui_manager_class_rva, manager, sizeof(std::uintptr_t)) ||
        !native_memory::has_access(
            manager + title_window_offset, sizeof(std::uintptr_t), false)) {
        return 0;
    }

    std::uintptr_t window = 0;
    if (!native_memory::read_pointer(manager + title_window_offset, window) ||
        !expected_class(
            base,
            title_window_class_rva,
            window,
            title_window_required_size)) {
        return 0;
    }
    return window;
}

[[nodiscard]] bool read_title_list(
    std::uintptr_t title_window,
    title_list_view& output) noexcept {
    output = {};
    if (!native_memory::read_pointer(title_window + title_list_offset, output.list) ||
        !native_memory::has_access(output.list, 0x10U, true)) {
        output = {};
        return false;
    }
    __try {
        output.items = *reinterpret_cast<const std::uintptr_t*>(
            output.list + title_list_items_offset);
        output.count = *reinterpret_cast<const std::uint32_t*>(
            output.list + title_list_length_offset);
        output.capacity = *reinterpret_cast<const std::uint32_t*>(
            output.list + title_list_capacity_offset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        output = {};
        return false;
    }
    if (output.count > output.capacity || output.capacity > title_capacity) {
        output = {};
        return false;
    }
    if (output.capacity != 0 &&
        (output.items == 0 || !native_memory::has_access(
            output.items,
            static_cast<std::size_t>(output.capacity) * sizeof(std::uintptr_t),
            true))) {
        output = {};
        return false;
    }
    return true;
}

[[nodiscard]] bool title_record(
    const title_list_view& list,
    std::uint32_t index,
    std::uintptr_t& record) noexcept {
    record = 0;
    if (index >= list.count || list.items == 0) {
        return false;
    }
    __try {
        record = reinterpret_cast<const std::uintptr_t*>(list.items)[index];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        record = 0;
        return false;
    }
    return native_memory::has_access(record, title_record_required_size, true);
}

[[nodiscard]] bool valid_status(std::uint32_t status) noexcept {
    const std::uint32_t stock = status & ~favorite_status_flag;
    return stock == 1U || stock == 3U || stock == 5U || stock == 7U;
}

[[nodiscard]] bool cached_favorite(std::int32_t title_id, bool& value) noexcept {
    value = false;
    for (std::size_t index = 0; index < favorite_cache.count; ++index) {
        if (favorite_cache.ids[index] == title_id) {
            value = favorite_cache.values[index] != 0;
            return true;
        }
    }
    return false;
}

void cache_favorite(std::int32_t title_id, bool value) noexcept {
    if (title_id < 0) {
        return;
    }
    for (std::size_t index = 0; index < favorite_cache.count; ++index) {
        if (favorite_cache.ids[index] == title_id) {
            favorite_cache.values[index] = value ? 1U : 0U;
            order_dirty = true;
            return;
        }
    }
    std::size_t index = favorite_cache.count;
    if (index < favorite_cache.ids.size()) {
        ++favorite_cache.count;
    } else {
        index = static_cast<std::uint32_t>(title_id) % favorite_cache.ids.size();
    }
    favorite_cache.ids[index] = title_id;
    favorite_cache.values[index] = value ? 1U : 0U;
    order_dirty = true;
}

[[nodiscard]] bool favorite_for(std::int32_t title_id, std::uint32_t status) noexcept {
    bool value = false;
    return cached_favorite(title_id, value) ? value :
        (status & favorite_status_flag) != 0;
}

void mix_signature(std::uint64_t& signature, const void* value, std::size_t size) noexcept {
    const auto* bytes = static_cast<const std::uint8_t*>(value);
    for (std::size_t index = 0; index < size; ++index) {
        signature ^= bytes[index];
        signature *= 1099511628211ULL;
    }
}

[[nodiscard]] std::uint64_t compute_list_signature(
    const title_list_view& list) noexcept {
    std::uint64_t signature = 1469598103934665603ULL;
    mix_signature(signature, &list.items, sizeof(list.items));
    mix_signature(signature, &list.count, sizeof(list.count));
    for (std::uint32_t index = 0; index < list.count; ++index) {
        std::uintptr_t record = 0;
        std::int32_t title_id = -1;
        std::uint32_t status = 0;
        if (title_record(list, index, record)) {
            (void)read_value(record + title_record_client_id_offset, title_id);
            (void)read_value(record + title_record_status_offset, status);
        }
        mix_signature(signature, &record, sizeof(record));
        mix_signature(signature, &title_id, sizeof(title_id));
        mix_signature(signature, &status, sizeof(status));
    }
    return signature;
}

[[nodiscard]] bool refresh_contract_valid(std::uintptr_t base) noexcept {
    const std::uintptr_t refresh = base + refresh_rva;
    return native_memory::has_access(
               refresh, refresh_signature.size(), false, true) &&
        std::memcmp(
            reinterpret_cast<const void*>(refresh),
            refresh_signature.data(),
            refresh_signature.size()) == 0;
}

[[nodiscard]] bool refresh_title_window(
    std::uintptr_t base,
    std::uintptr_t title_window) noexcept {
    if (!refresh_contract_valid(base)) {
        return false;
    }
    const std::uintptr_t refresh = base + refresh_rva;
    __try {
        __asm {
            mov eax, title_window
            call refresh
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool reorder_title_records(
    const title_list_view& list,
    bool& changed,
    std::array<std::uintptr_t, title_capacity>& original) noexcept {
    changed = false;
    original = {};
    if (list.count == 0 || list.items == 0) {
        return true;
    }

    std::array<std::uintptr_t, title_capacity> ordered{};
    std::array<std::uint8_t, title_capacity> present{};
    std::array<std::uint8_t, title_capacity> displayable{};
    std::array<std::uint8_t, title_capacity> favorite{};
    __try {
        std::memcpy(
            original.data(),
            reinterpret_cast<const void*>(list.items),
            static_cast<std::size_t>(list.count) * sizeof(std::uintptr_t));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }

    for (std::uint32_t index = 0; index < list.count; ++index) {
        const std::uintptr_t record = original[index];
        std::int32_t title_id = -1;
        std::uint32_t status = 0;
        if (!native_memory::has_access(record, title_record_required_size, true) ||
            !read_value(record + title_record_client_id_offset, title_id) ||
            !read_value(record + title_record_status_offset, status)) {
            continue;
        }
        present[index] = 1U;
        displayable[index] = valid_status(status) ? 1U : 0U;
        favorite[index] = displayable[index] != 0 && favorite_for(title_id, status) ? 1U : 0U;
    }

    std::size_t write = 0;
    for (const std::uint8_t desired : {std::uint8_t{1U}, std::uint8_t{0U}}) {
        for (std::uint32_t index = 0; index < list.count; ++index) {
            if (present[index] != 0 && displayable[index] != 0 &&
                favorite[index] == desired) {
                ordered[write++] = original[index];
            }
        }
    }
    for (std::uint32_t index = 0; index < list.count; ++index) {
        if (present[index] == 0 || displayable[index] == 0) {
            ordered[write++] = original[index];
        }
    }
    if (write != list.count) {
        return false;
    }
    changed = std::memcmp(
        original.data(),
        ordered.data(),
        static_cast<std::size_t>(list.count) * sizeof(std::uintptr_t)) != 0;
    if (!changed) {
        return true;
    }

    __try {
        std::memcpy(
            reinterpret_cast<void*>(list.items),
            ordered.data(),
            static_cast<std::size_t>(list.count) * sizeof(std::uintptr_t));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        changed = false;
        return false;
    }
    return true;
}

[[nodiscard]] bool reorder_and_refresh(
    std::uintptr_t base,
    std::uintptr_t title_window,
    const title_list_view& list,
    bool& changed) noexcept {
    std::array<std::uintptr_t, title_capacity> original{};
    if (!refresh_contract_valid(base) ||
        !reorder_title_records(list, changed, original)) {
        return false;
    }
    if (!changed) {
        return true;
    }
    if (refresh_title_window(base, title_window)) {
        return true;
    }

    __try {
        std::memcpy(
            reinterpret_cast<void*>(list.items),
            original.data(),
            static_cast<std::size_t>(list.count) * sizeof(std::uintptr_t));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    changed = false;
    return false;
}

[[nodiscard]] bool add_offset(
    std::int16_t origin,
    std::int32_t offset,
    std::int16_t& output) noexcept {
    const std::int32_t value = static_cast<std::int32_t>(origin) + offset;
    if (value < std::numeric_limits<std::int16_t>::min() ||
        value > std::numeric_limits<std::int16_t>::max()) {
        return false;
    }
    output = static_cast<std::int16_t>(value);
    return true;
}

[[nodiscard]] bool make_border(
    const stock_widget_border& parent,
    std::int32_t left,
    std::int32_t top,
    std::int32_t right,
    std::int32_t bottom,
    stock_widget_border& output) noexcept {
    return add_offset(parent.left, left, output.left) &&
        add_offset(parent.top, top, output.top) &&
        add_offset(parent.left, right, output.right) &&
        add_offset(parent.top, bottom, output.bottom) &&
        output.width() > 0 && output.height() > 0;
}

[[nodiscard]] bool set_owned_border(
    std::uintptr_t title_window,
    std::uint32_t child_offset,
    const stock_widget_border& border) noexcept {
    std::uintptr_t child = 0;
    std::uintptr_t parent = 0;
    return native_memory::read_pointer(title_window + child_offset, child) &&
        stock_widget_view(child).parent(parent) && parent == title_window &&
        stock_widget_view(child).set_border(border);
}

[[nodiscard]] bool reflow_title_text(
    std::uintptr_t title_window,
    bool extended) noexcept {
    std::uintptr_t left_panel = 0;
    std::uintptr_t parent = 0;
    stock_widget_border panel{};
    if (!native_memory::read_pointer(title_window + left_panel_offset, left_panel) ||
        !stock_widget_view(left_panel).parent(parent) || parent != title_window ||
        !stock_widget_view(left_panel).border(panel)) {
        return false;
    }

    const std::int32_t frame_left = extended ? 0x5E : 0x40;
    const std::int32_t text_left = extended ? 0x62 : 0x44;
    stock_widget_border frame{};
    stock_widget_border button{};
    stock_widget_border text{};
    if (!make_border(panel, frame_left, 0x34, 0x119, 0x4D, frame) ||
        !make_border(panel, frame_left, 0x34, 0x118, 0x4B, button) ||
        !make_border(panel, text_left, 0x30, 0x110, 0x15C, text)) {
        return false;
    }
    return set_owned_border(title_window, selected_row_frame_offset, frame) &&
        set_owned_border(title_window, title_button_offset, button) &&
        set_owned_border(title_window, scroll_list_offset, text) &&
        set_owned_border(title_window, title_text_layer_offset, text);
}

[[nodiscard]] bool scroll_offset(
    std::uintptr_t title_window,
    const title_list_view& list,
    std::int32_t& output) noexcept {
    output = 0;
    std::uintptr_t scroll = 0;
    std::uintptr_t parent = 0;
    if (!native_memory::read_pointer(title_window + scroll_list_offset, scroll) ||
        !stock_widget_view(scroll).parent(parent) || parent != title_window ||
        !read_value(scroll + scroll_offset_offset, output) || output < 0 ||
        static_cast<std::uint32_t>(output) > list.count) {
        output = 0;
        return false;
    }
    return true;
}

void sync_stock_button_index(
    std::uintptr_t base,
    std::uintptr_t title_window,
    std::uint32_t collection_offset,
    std::size_t row,
    std::int32_t display_index) noexcept {
    const std::uintptr_t slot = title_window + collection_offset +
        row * sizeof(std::uintptr_t);
    std::uintptr_t button = 0;
    std::uintptr_t parent = 0;
    std::uintptr_t expected = 0;
    std::uintptr_t actual = 0;
    if (!native_memory::read_pointer(slot, button) ||
        !native_memory::read_pointer(
            base + contracts::tnt::graphic_button_class_rva, expected) ||
        !native_memory::read_pointer(button, actual) || actual != expected ||
        !native_memory::has_access(button, 0xE4U, true) ||
        !stock_widget_view(button).parent(parent) || parent != title_window) {
        return;
    }
    __try {
        *reinterpret_cast<std::int32_t*>(button + 0x60U) = display_index;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

[[nodiscard]] ui::wire::widget_record make_header_icon(
    const ui::bounds& bounds) noexcept {
    ui::wire::widget_record record{};
    record.id = {1U, 1U};
    record.kind = ui::widget_kind::icon_slot;
    record.rectangle = bounds;
    record.flags = ui::wire::widget_visible;
    record.resource_id = favorite_icon_sheet;
    record.visual_style = static_cast<std::uint32_t>(
        ui::slot_content_kind::static_sprite);
    record.sprite_states = {favorite_icon, favorite_icon, favorite_icon};
    return record;
}

[[nodiscard]] ui::wire::widget_record make_checkbox(
    std::uint32_t slot,
    const ui::bounds& bounds,
    std::uint32_t action,
    bool visible,
    bool checked) noexcept {
    ui::wire::widget_record record{};
    record.id = {slot, 1U};
    record.kind = ui::widget_kind::graphic_button;
    record.rectangle = bounds;
    record.action = action;
    record.visual_style = static_cast<std::uint32_t>(checked
        ? ui::button_skin::title_favorite_checked
        : ui::button_skin::title_favorite_unchecked);
    record.flags = static_cast<std::uint16_t>(
        (visible ? ui::wire::widget_visible : 0U) |
        (visible ? ui::wire::widget_enabled : 0U));
    return record;
}

[[nodiscard]] bool format_favorite_packet(
    std::int32_t title_id,
    bool favorite,
    std::array<char, 64>& output,
    std::size_t& size) noexcept {
    constexpr std::string_view prefix = "arc_titlefav ";
    std::memcpy(output.data(), prefix.data(), prefix.size());
    char* cursor = output.data() + prefix.size();
    char* const end = output.data() + output.size();
    const auto id = std::to_chars(cursor, end, title_id);
    if (id.ec != std::errc{} || id.ptr == end) {
        size = 0;
        return false;
    }
    cursor = id.ptr;
    *cursor++ = ' ';
    *cursor++ = favorite ? '1' : '0';
    size = static_cast<std::size_t>(cursor - output.data());
    return true;
}

void clear_ui_thread_state(bool clear_controls) noexcept {
    favorite_cache = {};
    scoped_character_id = 0;
    layout_owner = 0;
    layout_extended = false;
    order_dirty = true;
    checkbox_resync_pending = false;
    list_signature = 0;
    if (clear_controls) {
        controls = {};
    }
}

extern "C" void __cdecl arcane_prepare_title_refresh(
    std::uintptr_t title_window) noexcept {
    if (!feature_enabled(ipc::feature_id::title_favorite) || title_window == 0) {
        return;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || resolve_title_window(base) != title_window) {
        return;
    }

    const LONG observed_reset = ::InterlockedCompareExchange(&reset_epoch, 0, 0);
    if (applied_reset_epoch != observed_reset) {
        clear_ui_thread_state(false);
        applied_reset_epoch = observed_reset;
    }
    const std::int32_t character_id = current_player_character_id();
    if (character_id <= 0) {
        return;
    }
    if (character_id != scoped_character_id) {
        favorite_cache = {};
        scoped_character_id = character_id;
        order_dirty = true;
        list_signature = 0;
    }

    title_list_view list{};
    if (!read_title_list(title_window, list)) {
        return;
    }
    const std::uint64_t observed_signature = compute_list_signature(list);
    if (!order_dirty && observed_signature == list_signature) {
        return;
    }

    std::array<std::uintptr_t, title_capacity> original{};
    bool changed = false;
    if (!reorder_title_records(list, changed, original)) {
        return;
    }
    list_signature = compute_list_signature(list);
    order_dirty = false;
}

void hide_controls() noexcept {
    for (native_widget_node& node : controls.nodes) {
        if (node.object != 0 && node.parent == controls.parent_lease &&
            stock_widget_view(node.object).live(true)) {
            (void)stock_widget_view(node.object).set_handling_click(false);
            (void)stock_widget_view(node.object).set_visible(false);
        }
    }
}

void local_title_action(std::uint32_t action, std::uint32_t) noexcept {
    if (!feature_enabled(ipc::feature_id::title_favorite) ||
        current_player_character_id() <= 0) {
        return;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    const std::uintptr_t title_window = base != 0 ? resolve_title_window(base) : 0;
    bool window_visible = false;
    if (title_window == 0 || title_window != controls.parent_lease ||
        !stock_widget_view(title_window).visible(window_visible) || !window_visible) {
        return;
    }

    if (action < row_action_first ||
        action >= row_action_first + visible_row_count) {
        return;
    }
    const std::size_t row = action - row_action_first;
    const native_widget_node& button = controls.nodes[row + 1U];
    if (button.object == 0 || button.parent != title_window ||
        button.action.action != action || !stock_widget_view(button.object).live(true)) {
        return;
    }

    title_list_view list{};
    std::int32_t first = 0;
    if (!read_title_list(title_window, list) ||
        !scroll_offset(title_window, list, first)) {
        return;
    }
    const std::int64_t display = static_cast<std::int64_t>(first) +
        static_cast<std::int64_t>(row);
    if (display < 0 || display >= list.count) {
        return;
    }
    std::uintptr_t record = 0;
    std::int32_t title_id = -1;
    std::uint32_t status = 0;
    if (!title_record(list, static_cast<std::uint32_t>(display), record) ||
        !read_value(record + title_record_client_id_offset, title_id) ||
        !read_value(record + title_record_status_offset, status) ||
        title_id < 0 || !valid_status(status) || (status & 1U) == 0) {
        return;
    }

    const bool next = !favorite_for(title_id, status);
    std::array<char, 64> packet{};
    std::size_t packet_size = 0;
    if (!format_favorite_packet(title_id, next, packet, packet_size) ||
        !send_client_packet(packet.data(), packet_size)) {
        return;
    }
    cache_favorite(title_id, next);
    bool changed = false;
    if (reorder_and_refresh(base, title_window, list, changed)) {
        title_list_view refreshed{};
        list_signature = read_title_list(title_window, refreshed) ?
            compute_list_signature(refreshed) : 0;
        order_dirty = false;
        sync_title_favorite_ui_impl(true);
    }
    // The stock graphic-button click handler toggles its own checked state
    // after this callback returns. Reapply every visible checkbox on the next
    // UI reconciliation so the physical row cannot retain the clicked state
    // after the title records have been reordered underneath it.
    checkbox_resync_pending = true;
}

[[nodiscard]] bool render_controls(
    std::uintptr_t base,
    std::uintptr_t title_window,
    const title_list_view& list) noexcept {
    std::uintptr_t left_panel = 0;
    std::uintptr_t parent = 0;
    stock_widget_border panel{};
    std::int32_t first = 0;
    if (!native_memory::read_pointer(title_window + left_panel_offset, left_panel) ||
        !stock_widget_view(left_panel).parent(parent) || parent != title_window ||
        !stock_widget_view(left_panel).border(panel) ||
        !scroll_offset(title_window, list, first)) {
        return false;
    }

    std::array<ui::wire::widget_record, control_count> records{};
    records[0] = make_header_icon(
        {static_cast<std::int32_t>(panel.left) + favorite_column_left,
         static_cast<std::int32_t>(panel.top) + header_top,
         control_size,
         control_size});

    for (std::size_t row = 0; row < visible_row_count; ++row) {
        const std::int64_t display = static_cast<std::int64_t>(first) +
            static_cast<std::int64_t>(row);
        std::uintptr_t record = 0;
        std::int32_t title_id = -1;
        std::uint32_t status = 0;
        const bool visible = display >= 0 && display < list.count &&
            title_record(list, static_cast<std::uint32_t>(display), record) &&
            read_value(record + title_record_client_id_offset, title_id) &&
            read_value(record + title_record_status_offset, status) &&
            title_id >= 0 && valid_status(status) && (status & 1U) != 0;
        const bool favorite = visible && favorite_for(title_id, status);
        records[row + 1U] = make_checkbox(
            static_cast<std::uint32_t>(row + 2U),
            {static_cast<std::int32_t>(panel.left) + favorite_column_left,
             static_cast<std::int32_t>(panel.top) + row_top +
                 static_cast<std::int32_t>(row) * row_height,
             control_size,
            control_size},
            row_action_first + static_cast<std::uint32_t>(row),
            visible,
            favorite);
        const std::int32_t stock_index = display >= std::numeric_limits<std::int32_t>::min() &&
                display <= std::numeric_limits<std::int32_t>::max()
            ? static_cast<std::int32_t>(display)
            : -1;
        sync_stock_button_index(
            base, title_window, first_stock_buttons_offset, row, stock_index);
        sync_stock_button_index(
            base, title_window, second_stock_buttons_offset, row, stock_index);
    }

    const bool committed = commit_tnt_tree_under(
        ipc::feature_id::title_favorite,
        title_window,
        records.data(),
        records.size(),
        controls.nodes.data(),
        controls.nodes.size(),
        controls.parent_lease,
        local_title_action);
    if (!committed) {
        return false;
    }

    // Match the stock title refresh contract: +0x60 identifies the absolute
    // list entry represented by each visible row.
    for (std::size_t row = 0; row < visible_row_count; ++row) {
        native_widget_node& node = controls.nodes[row + 1U];
        const std::int64_t display = static_cast<std::int64_t>(first) +
            static_cast<std::int64_t>(row);
        const std::int32_t stock_index = display >= 0 && display < list.count
            ? static_cast<std::int32_t>(display)
            : -1;
        if (node.object == 0 || node.parent != title_window ||
            !native_memory::has_access(node.object + 0x60U, sizeof(stock_index), true)) {
            continue;
        }
        __try {
            *reinterpret_cast<std::int32_t*>(node.object + 0x60U) = stock_index;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }
    return true;
}

} // namespace

bool install_title_favorite_hooks() noexcept {
    const LONG current = ::InterlockedCompareExchange(&refresh_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }

    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        ::InterlockedExchange(&refresh_hook_state, 0);
        return false;
    }
    const std::uintptr_t expected_original = base + refresh_rva;
    arcane_title_refresh_original = expected_original;
    for (std::size_t index = 0; index < refresh_call_rvas.size(); ++index) {
        hooking::relative_call_spec specification{};
        specification.target = reinterpret_cast<std::byte*>(
            base + refresh_call_rvas[index]);
        specification.hook = arcane_title_refresh_probe;
        specification.expected_original = expected_original;
        specification.expected = refresh_call_signatures[index];
        std::uintptr_t observed_original = 0;
        if (!hooking::install_relative_call(specification, observed_original) ||
            observed_original != expected_original) {
            ::InterlockedExchange(&refresh_hook_state, 0);
            return false;
        }
    }

    ::InterlockedExchange(&refresh_hook_state, 2);
    return true;
}

void sync_title_favorite_ui_impl(bool allow_hidden) noexcept {
    if (::InterlockedExchange(&sync_running, 1) != 0) {
        return;
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    const std::uintptr_t title_window = base != 0 ? resolve_title_window(base) : 0;
    const LONG observed_reset = ::InterlockedCompareExchange(&reset_epoch, 0, 0);
    if (applied_reset_epoch != observed_reset) {
        clear_ui_thread_state(false);
        applied_reset_epoch = observed_reset;
    }

    if (!feature_enabled(ipc::feature_id::title_favorite)) {
        if (title_window != 0 && layout_owner == title_window && layout_extended) {
            (void)reflow_title_text(title_window, false);
        }
        hide_controls();
        layout_extended = false;
        ::InterlockedExchange(&sync_running, 0);
        return;
    }

    const std::int32_t character_id = current_player_character_id();
    if (character_id != scoped_character_id) {
        favorite_cache = {};
        scoped_character_id = character_id;
        order_dirty = true;
        list_signature = 0;
    }
    bool window_visible = false;
    if (character_id <= 0 || title_window == 0 ||
        !stock_widget_view(title_window).visible(window_visible) ||
        (!window_visible && !allow_hidden)) {
        ::InterlockedExchange(&sync_running, 0);
        return;
    }
    if (layout_owner != title_window) {
        layout_owner = title_window;
        layout_extended = false;
        order_dirty = true;
        list_signature = 0;
        favorite_cache = {};
    }

    title_list_view list{};
    if (!read_title_list(title_window, list)) {
        hide_controls();
        ::InterlockedExchange(&sync_running, 0);
        return;
    }
    const std::uint64_t observed_signature = compute_list_signature(list);
    if (observed_signature != list_signature) {
        order_dirty = true;
    }
    if (order_dirty) {
        bool changed = false;
        if (reorder_and_refresh(base, title_window, list, changed)) {
            title_list_view refreshed{};
            if (read_title_list(title_window, refreshed)) {
                list = refreshed;
                list_signature = compute_list_signature(list);
            } else {
                list_signature = 0;
            }
            order_dirty = false;
        }
    } else {
        list_signature = observed_signature;
    }

    if (checkbox_resync_pending) {
        for (std::size_t row = 0; row < visible_row_count; ++row) {
            controls.nodes[row + 1U].content_signature = 0;
        }
    }
    if ((!layout_extended && !reflow_title_text(title_window, true)) ||
        !render_controls(base, title_window, list)) {
        hide_controls();
        ::InterlockedExchange(&sync_running, 0);
        return;
    }
    checkbox_resync_pending = false;
    layout_extended = true;
    ::InterlockedExchange(&sync_running, 0);
}

void sync_title_favorite_ui() noexcept {
    sync_title_favorite_ui_impl(false);
}

void reset_title_favorite() noexcept {
    ::InterlockedExchange(&sync_running, 0);
    ::InterlockedExchange(&reset_epoch, 0);
    applied_reset_epoch = 0;
    clear_ui_thread_state(true);
}

void notify_title_favorite_connection_closed() noexcept {
    (void)::InterlockedIncrement(&reset_epoch);
}

} // namespace arcane::agent
