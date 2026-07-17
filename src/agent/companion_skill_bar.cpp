#include "companion_skill_bar.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <string_view>
#include <type_traits>

#include <arcane/contracts/client_contract.generated.hpp>
#include <arcane/ipc/protocol.hpp>

#include "feature_gate.hpp"
#include "native_memory.hpp"
#include "native_state_sampler.hpp"
#include "stock_widget_view.hpp"
#include "ui_thread_dispatcher.hpp"

namespace arcane::agent {
namespace {

constexpr std::size_t maximum_children = 512U;
constexpr std::size_t companion_slot_count = 3U;
constexpr std::uintptr_t companion_slots_offset = 0xCCU;
constexpr std::uintptr_t quick_slot_item_copy_offset = 0xB0U;
constexpr std::size_t quick_slot_item_copy_size = 8U * sizeof(std::uint32_t);
constexpr std::uintptr_t labels_line_count_offset = 0x72U;
constexpr std::uintptr_t labels_text_positions_offset = 0x8CU;
constexpr std::size_t maximum_label_lines = 64U;
constexpr std::size_t main_shortcut_label_line_count = 30U;
constexpr std::int16_t main_grid_first_slot_left = 2;
constexpr std::int16_t main_grid_first_slot_top = 29;
constexpr std::int16_t main_shortcut_label_inset_x = 5;
constexpr std::int16_t main_shortcut_label_inset_y = 5;
constexpr ULONGLONG state_settle_window_ms = 120U;
constexpr ULONGLONG layout_settle_window_ms = 250U;
constexpr ULONGLONG minimum_sync_interval_ms = 15U;
constexpr ULONGLONG maintenance_interval_ms = 1000U;

struct text_position final {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t pixels_per_line = 0;
    std::int16_t line_spacing = 0;
    std::uintptr_t text = 0;
    std::uint8_t visible = 0;
    std::array<std::uint8_t, 3> padding{};
};
static_assert(sizeof(text_position) == 16U);

struct grid_metrics final {
    std::int16_t first_slot_left = 0;
    std::int16_t first_slot_top = 0;
    std::int16_t column_step = 0;
    std::int16_t row_step = 0;
    std::int16_t slot_width = 0;
    std::int16_t slot_height = 0;
};

struct merged_layout final {
    stock_widget_border main{};
    std::int16_t main_child_shift_x = 0;
    std::int16_t main_child_shift_y = 0;
    stock_widget_border pet{};
    stock_widget_border partner{};
    std::array<std::int16_t, companion_slot_count> slot_tops{};
    std::int16_t slot_width = 0;
    std::int16_t slot_height = 0;
};

enum class label_mode : std::uint8_t {
    top_level,
    composite,
};

alignas(4) volatile LONG pet_slot_mask = 0;
alignas(4) volatile LONG partner_slot_mask = 0;
alignas(4) volatile LONG requested_generation = 1;
alignas(4) volatile LONG applied_generation = 0;
alignas(8) volatile LONG64 settle_deadline_ms = 0;

// These are accessed only by the installed stock UI-thread message filter.
ULONGLONG last_sync_attempt_ms = 0;
ULONGLONG next_maintenance_ms = 0;

constexpr std::uint32_t symbol_rva(std::string_view name) noexcept {
    for (const contracts::symbol_contract& symbol : contracts::symbols) {
        if (symbol.name == name) {
            return symbol.rva;
        }
    }
    return 0;
}

constexpr std::uint32_t main_widget_rva = symbol_rva("MainSkillBarWidget");
constexpr std::uint32_t partner_widget_rva = symbol_rva("PartnerSkillBarWidget");
constexpr std::uint32_t pet_widget_rva = symbol_rva("PetSkillBarWidget");
static_assert(main_widget_rva == 0x0038EBB4U);
static_assert(partner_widget_rva == 0x0038EF7CU);
static_assert(pet_widget_rva == 0x0038F694U);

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

template <typename T>
[[nodiscard]] bool write_value(std::uintptr_t address, const T& value) noexcept {
    static_assert(std::is_trivially_copyable_v<T>);
    if (!native_memory::has_access(address, sizeof(T), true)) {
        return false;
    }
    __try {
        T current{};
        std::memcpy(&current, reinterpret_cast<const void*>(address), sizeof(T));
        if (std::memcmp(&current, &value, sizeof(T)) != 0) {
            std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(T));
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool checked_i16(std::int32_t value, std::int16_t& output) noexcept {
    if (value < std::numeric_limits<std::int16_t>::min() ||
        value > std::numeric_limits<std::int16_t>::max()) {
        output = 0;
        return false;
    }
    output = static_cast<std::int16_t>(value);
    return true;
}

[[nodiscard]] std::string_view next_token(
    std::string_view packet,
    std::size_t& cursor) noexcept {
    while (cursor < packet.size() &&
        (packet[cursor] == ' ' || packet[cursor] == '\t' ||
            packet[cursor] == '\r' || packet[cursor] == '\n')) {
        ++cursor;
    }
    const std::size_t begin = cursor;
    while (cursor < packet.size() && packet[cursor] != ' ' && packet[cursor] != '\t' &&
        packet[cursor] != '\r' && packet[cursor] != '\n' && packet[cursor] != '\0') {
        ++cursor;
    }
    return packet.substr(begin, cursor - begin);
}

[[nodiscard]] bool parse_i32(std::string_view token, std::int32_t& output) noexcept {
    output = 0;
    if (token.empty()) {
        return false;
    }
    const auto result = std::from_chars(token.data(), token.data() + token.size(), output);
    return result.ec == std::errc{} && result.ptr == token.data() + token.size();
}

void extend_settle_window(ULONGLONG duration_ms) noexcept {
    const LONG64 desired = static_cast<LONG64>(::GetTickCount64() + duration_ms);
    LONG64 current = ::InterlockedCompareExchange64(&settle_deadline_ms, 0, 0);
    while (current < desired) {
        const LONG64 observed =
            ::InterlockedCompareExchange64(&settle_deadline_ms, desired, current);
        if (observed == current) {
            break;
        }
        current = observed;
    }
}

void request_sync(ULONGLONG duration_ms) noexcept {
    (void)::InterlockedIncrement(&requested_generation);
    extend_settle_window(duration_ms);
    wake_ui_thread_dispatcher();
}

[[nodiscard]] bool parse_slot_activity(
    std::string_view packet,
    std::string_view header) noexcept {
    std::size_t cursor = header.size();
    if (header == "petski") {
        std::int32_t first = 0;
        if (!parse_i32(next_token(packet, cursor), first)) {
            return false;
        }
        LONG mask = 0;
        if (first != -2 && first != -3) {
            if (first > 0) {
                mask |= 1;
            }
            for (std::size_t index = 1; index < companion_slot_count; ++index) {
                std::int32_t value = 0;
                if (parse_i32(next_token(packet, cursor), value) && value > 0) {
                    mask |= static_cast<LONG>(1U << index);
                }
            }
        }
        ::InterlockedExchange(&pet_slot_mask, mask);
        return true;
    }
    if (header == "dpski") {
        std::int32_t first = 0;
        if (parse_i32(next_token(packet, cursor), first) && first == 0) {
            ::InterlockedExchange(&partner_slot_mask, 0);
            return true;
        }
        return false;
    }
    if (header == "pski") {
        LONG mask = 0;
        for (std::size_t index = 0; index < companion_slot_count; ++index) {
            std::int32_t value = 0;
            if (parse_i32(next_token(packet, cursor), value) && value > 0) {
                mask |= static_cast<LONG>(1U << index);
            }
        }
        ::InterlockedExchange(&partner_slot_mask, mask);
        return true;
    }
    return false;
}

[[nodiscard]] bool line_count(std::uintptr_t widget, std::size_t& output) noexcept {
    output = 0;
    std::uint16_t count = 0;
    std::uintptr_t positions = 0;
    if (!read_value(widget + labels_line_count_offset, count) || count > maximum_label_lines ||
        !read_value(widget + labels_text_positions_offset, positions) || positions == 0 ||
        !native_memory::has_access(
            positions, static_cast<std::size_t>(count) * sizeof(text_position), true)) {
        return false;
    }
    output = count;
    return true;
}

[[nodiscard]] bool is_shortcut_label_overlay(std::uintptr_t widget) noexcept {
    std::size_t count = 0;
    stock_widget_border border{};
    return line_count(widget, count) && count >= main_shortcut_label_line_count &&
        stock_widget_view(widget).border(border) && border.width() > 400 && border.height() > 80;
}

[[nodiscard]] bool move_widget(
    std::uintptr_t widget,
    std::int16_t delta_x,
    std::int16_t delta_y) noexcept {
    stock_widget_border border{};
    if (!stock_widget_view(widget).border(border)) {
        return false;
    }
    stock_widget_border moved{};
    return checked_i16(static_cast<std::int32_t>(border.left) + delta_x, moved.left) &&
        checked_i16(static_cast<std::int32_t>(border.right) + delta_x, moved.right) &&
        checked_i16(static_cast<std::int32_t>(border.top) + delta_y, moved.top) &&
        checked_i16(static_cast<std::int32_t>(border.bottom) + delta_y, moved.bottom) &&
        stock_widget_view(widget).set_border(moved);
}

[[nodiscard]] bool set_local_border(
    std::uintptr_t widget,
    std::int16_t left,
    std::int16_t top,
    std::int16_t width,
    std::int16_t height) noexcept {
    stock_widget_border border{left, top, 0, 0};
    return checked_i16(static_cast<std::int32_t>(left) + width, border.right) &&
        checked_i16(static_cast<std::int32_t>(top) + height, border.bottom) &&
        stock_widget_view(widget).set_border(border);
}

[[nodiscard]] std::int16_t most_common_dimension(
    std::span<const stock_widget_border> borders,
    bool width) noexcept {
    std::int16_t selected = 0;
    std::size_t selected_count = 0;
    for (std::size_t index = 0; index < borders.size(); ++index) {
        const std::int16_t value = static_cast<std::int16_t>(
            width ? borders[index].width() : borders[index].height());
        std::size_t count = 0;
        for (const stock_widget_border& candidate : borders) {
            count += (width ? candidate.width() : candidate.height()) == value ? 1U : 0U;
        }
        if (count > selected_count || (count == selected_count && value > selected)) {
            selected = value;
            selected_count = count;
        }
    }
    return selected;
}

[[nodiscard]] std::size_t sorted_unique(
    std::span<std::int16_t> values,
    std::size_t count) noexcept {
    std::sort(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(count));
    const auto last = std::unique(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(count));
    return static_cast<std::size_t>(last - values.begin());
}

[[nodiscard]] std::int16_t smallest_positive_step(
    std::span<const std::int16_t> values) noexcept {
    std::int16_t result = 0;
    for (std::size_t index = 1; index < values.size(); ++index) {
        const std::int32_t step =
            static_cast<std::int32_t>(values[index]) - values[index - 1U];
        if (step > 0 && step <= std::numeric_limits<std::int16_t>::max() &&
            (result == 0 || step < result)) {
            result = static_cast<std::int16_t>(step);
        }
    }
    return result;
}

[[nodiscard]] bool derive_grid_metrics(
    std::uintptr_t main_widget,
    std::uintptr_t partner_widget,
    std::uintptr_t pet_widget,
    grid_metrics& output) noexcept {
    output = {};
    std::array<std::uintptr_t, maximum_children> children{};
    std::size_t child_count = 0;
    if (!stock_widget_view(main_widget).children(children, child_count)) {
        return false;
    }

    std::array<stock_widget_border, maximum_children> slots{};
    std::size_t slot_count = 0;
    for (std::size_t index = 0; index < child_count; ++index) {
        const std::uintptr_t child = children[index];
        if (child == 0 || child == partner_widget || child == pet_widget) {
            continue;
        }
        std::uintptr_t parent = 0;
        bool visible = false;
        stock_widget_border border{};
        const stock_widget_view view(child);
        if (!view.parent(parent) || parent != main_widget || !view.visible(visible) || !visible ||
            !view.border(border)) {
            continue;
        }
        if (border.width() >= 30 && border.width() <= 48 &&
            border.height() >= 30 && border.height() <= 48) {
            slots[slot_count++] = border;
        }
    }
    if (slot_count < 6U) {
        return false;
    }
    const std::span<const stock_widget_border> slot_span(slots.data(), slot_count);
    output.slot_width = most_common_dimension(slot_span, true);
    output.slot_height = most_common_dimension(slot_span, false);

    std::array<std::int16_t, maximum_children> row_tops{};
    for (std::size_t index = 0; index < slot_count; ++index) {
        row_tops[index] = slots[index].top;
    }
    const std::size_t row_count = sorted_unique(row_tops, slot_count);
    if (row_count < 3U) {
        return false;
    }
    output.row_step = smallest_positive_step(
        std::span<const std::int16_t>(row_tops.data(), row_count));
    output.first_slot_top = row_tops[0];

    std::int16_t anchor_row = row_tops[0];
    std::size_t anchor_count = 0;
    for (std::size_t row = 0; row < row_count; ++row) {
        std::size_t count = 0;
        for (std::size_t index = 0; index < slot_count; ++index) {
            count += slots[index].top == row_tops[row] ? 1U : 0U;
        }
        if (count >= anchor_count) {
            anchor_row = row_tops[row];
            anchor_count = count;
        }
    }

    std::array<std::int16_t, maximum_children> anchor_lefts{};
    std::size_t anchor_left_count = 0;
    output.first_slot_left = std::numeric_limits<std::int16_t>::max();
    for (std::size_t index = 0; index < slot_count; ++index) {
        output.first_slot_left = (std::min)(output.first_slot_left, slots[index].left);
        if (slots[index].top == anchor_row) {
            anchor_lefts[anchor_left_count++] = slots[index].left;
        }
    }
    anchor_left_count = sorted_unique(anchor_lefts, anchor_left_count);
    if (anchor_left_count < 3U) {
        return false;
    }
    output.column_step = smallest_positive_step(
        std::span<const std::int16_t>(anchor_lefts.data(), anchor_left_count));
    return output.slot_width > 0 && output.slot_height > 0 && output.row_step > 0 &&
        output.column_step > 0;
}

[[nodiscard]] bool make_layout(
    const stock_widget_border& main,
    const grid_metrics& metrics,
    merged_layout& output) noexcept {
    output = {};
    const std::int32_t reserved_width = static_cast<std::int32_t>(metrics.column_step) * 2;
    const std::int32_t desired_first_left = main_grid_first_slot_left + reserved_width;
    const std::int32_t main_left = static_cast<std::int32_t>(main.left) +
        metrics.first_slot_left - desired_first_left;
    const std::int32_t main_top = static_cast<std::int32_t>(main.top) +
        metrics.first_slot_top - main_grid_first_slot_top;
    output.main.right = main.right;
    output.main.bottom = main.bottom;
    if (!checked_i16(main_left, output.main.left) || !checked_i16(main_top, output.main.top) ||
        output.main.width() <= 0 || output.main.height() <= 0 ||
        !checked_i16(static_cast<std::int32_t>(main.left) - main_left,
            output.main_child_shift_x) ||
        !checked_i16(static_cast<std::int32_t>(main.top) - main_top,
            output.main_child_shift_y)) {
        return false;
    }

    std::int16_t companion_height = 0;
    std::int16_t partner_left = 0;
    if (!checked_i16(static_cast<std::int32_t>(metrics.row_step) * 2 +
            metrics.slot_height, companion_height) ||
        !checked_i16(static_cast<std::int32_t>(main_grid_first_slot_left) +
            metrics.column_step, partner_left)) {
        return false;
    }
    output.pet = {main_grid_first_slot_left, main_grid_first_slot_top, 0, 0};
    output.partner = {partner_left, main_grid_first_slot_top, 0, 0};
    if (!checked_i16(static_cast<std::int32_t>(output.pet.left) + metrics.slot_width,
            output.pet.right) ||
        !checked_i16(static_cast<std::int32_t>(output.pet.top) + companion_height,
            output.pet.bottom) ||
        !checked_i16(static_cast<std::int32_t>(output.partner.left) + metrics.slot_width,
            output.partner.right) ||
        !checked_i16(static_cast<std::int32_t>(output.partner.top) + companion_height,
            output.partner.bottom) ||
        !checked_i16(static_cast<std::int32_t>(metrics.row_step) * 2,
            output.slot_tops[0])) {
        return false;
    }
    output.slot_tops[1] = metrics.row_step;
    output.slot_tops[2] = 0;
    output.slot_width = metrics.slot_width;
    output.slot_height = metrics.slot_height;
    return true;
}

[[nodiscard]] bool clear_inactive_slot(std::uintptr_t slot) noexcept {
    const std::uintptr_t address = slot + quick_slot_item_copy_offset;
    if (!native_memory::has_access(address, quick_slot_item_copy_size, true)) {
        return false;
    }
    __try {
        auto* bytes = reinterpret_cast<std::byte*>(address);
        bool nonzero = false;
        for (std::size_t index = 0; index < quick_slot_item_copy_size; ++index) {
            nonzero = nonzero || bytes[index] != std::byte{0};
        }
        if (nonzero) {
            ::SecureZeroMemory(bytes, quick_slot_item_copy_size);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool set_nested_labels_visible(
    std::uintptr_t slot,
    const merged_layout& layout,
    bool visible) noexcept {
    std::array<std::uintptr_t, maximum_children> children{};
    std::size_t count = 0;
    if (!stock_widget_view(slot).children(children, count)) {
        return false;
    }
    for (std::size_t index = 0; index < count; ++index) {
        const std::uintptr_t child = children[index];
        std::uintptr_t parent = 0;
        stock_widget_border border{};
        const stock_widget_view view(child);
        if (child == 0 || !view.parent(parent) || parent != slot || !view.border(border)) {
            continue;
        }
        if (border.width() <= layout.slot_width && border.height() <= layout.slot_height) {
            if (!view.set_visible(visible) || !view.set_handling_click(false)) {
                return false;
            }
        }
    }
    return true;
}

[[nodiscard]] bool write_label_position(
    std::uintptr_t labels,
    std::size_t index,
    std::int16_t x,
    std::int16_t y) noexcept {
    std::size_t count = 0;
    std::uintptr_t positions = 0;
    if (!line_count(labels, count) || index >= count ||
        !read_value(labels + labels_text_positions_offset, positions)) {
        return false;
    }
    text_position position{};
    if (!read_value(positions + index * sizeof(text_position), position)) {
        return false;
    }
    position.x = x;
    position.y = y;
    return write_value(positions + index * sizeof(text_position), position);
}

[[nodiscard]] bool sync_main_overlay_text(
    std::uintptr_t labels,
    const merged_layout& layout) noexcept {
    std::size_t count = 0;
    std::uintptr_t positions = 0;
    if (!line_count(labels, count) || count < main_shortcut_label_line_count ||
        !read_value(labels + labels_text_positions_offset, positions)) {
        return false;
    }
    std::int16_t minimum_x = std::numeric_limits<std::int16_t>::max();
    std::int16_t minimum_y = std::numeric_limits<std::int16_t>::max();
    for (std::size_t index = 0; index < main_shortcut_label_line_count; ++index) {
        text_position position{};
        if (!read_value(positions + index * sizeof(text_position), position)) {
            return false;
        }
        minimum_x = (std::min)(minimum_x, position.x);
        minimum_y = (std::min)(minimum_y, position.y);
    }
    const std::int16_t column_step =
        static_cast<std::int16_t>(layout.partner.left - layout.pet.left);
    std::int16_t desired_x = 0;
    if (!checked_i16(static_cast<std::int32_t>(layout.pet.left) + column_step * 2 +
            main_shortcut_label_inset_x, desired_x)) {
        return false;
    }
    const std::int16_t desired_y =
        static_cast<std::int16_t>(main_grid_first_slot_top + main_shortcut_label_inset_y);
    const std::int32_t delta_x = static_cast<std::int32_t>(desired_x) - minimum_x;
    const std::int32_t delta_y = static_cast<std::int32_t>(desired_y) - minimum_y;
    for (std::size_t index = 0; index < main_shortcut_label_line_count; ++index) {
        text_position position{};
        if (!read_value(positions + index * sizeof(text_position), position) ||
            !checked_i16(static_cast<std::int32_t>(position.x) + delta_x, position.x) ||
            !checked_i16(static_cast<std::int32_t>(position.y) + delta_y, position.y) ||
            !write_value(positions + index * sizeof(text_position), position)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool sync_main_overlays(
    std::uintptr_t main_widget,
    const merged_layout& layout) noexcept {
    std::array<std::uintptr_t, maximum_children> children{};
    std::size_t count = 0;
    if (!stock_widget_view(main_widget).children(children, count)) {
        return false;
    }
    for (std::size_t index = 0; index < count; ++index) {
        const std::uintptr_t child = children[index];
        std::uintptr_t parent = 0;
        stock_widget_border border{};
        const stock_widget_view view(child);
        if (child == 0 || !view.parent(parent) || parent != main_widget ||
            !is_shortcut_label_overlay(child) || !view.border(border)) {
            continue;
        }
        const std::int32_t height = (std::max)(border.height(), layout.main.height());
        std::int16_t checked_height = 0;
        if (!checked_i16(height, checked_height) ||
            !set_local_border(child, 0, 0, static_cast<std::int16_t>(border.width()),
                checked_height) ||
            !sync_main_overlay_text(child, layout) || !view.set_handling_click(false)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool sync_companion_column(
    std::uintptr_t widget,
    const merged_layout& layout,
    label_mode mode,
    LONG active_mask) noexcept {
    std::array<std::uintptr_t, maximum_children> children{};
    std::size_t child_count = 0;
    if (!stock_widget_view(widget).children(children, child_count)) {
        return false;
    }

    std::array<std::uintptr_t, companion_slot_count> slots{};
    std::size_t slot_count = 0;
    for (std::size_t index = 0; index < companion_slot_count; ++index) {
        std::uintptr_t slot = 0;
        if (!read_value(widget + companion_slots_offset + index * sizeof(std::uintptr_t), slot)) {
            return false;
        }
        if (slot != 0 && stock_widget_view(slot).live(true) &&
            std::find(slots.begin(), slots.begin() + static_cast<std::ptrdiff_t>(slot_count), slot) ==
                slots.begin() + static_cast<std::ptrdiff_t>(slot_count)) {
            slots[slot_count++] = slot;
        }
    }

    std::array<std::uintptr_t, companion_slot_count> labels{};
    std::size_t label_count = 0;
    std::array<std::uintptr_t, maximum_children> composite_labels{};
    std::size_t composite_count = 0;
    for (std::size_t index = 0; index < child_count; ++index) {
        const std::uintptr_t child = children[index];
        std::uintptr_t parent = 0;
        stock_widget_border border{};
        const stock_widget_view view(child);
        if (child == 0 || !view.parent(parent) || parent != widget || !view.border(border)) {
            continue;
        }
        if (border.width() == layout.slot_width && border.height() == layout.slot_height) {
            const auto end = slots.begin() + static_cast<std::ptrdiff_t>(slot_count);
            if (slot_count < companion_slot_count &&
                std::find(slots.begin(), end, child) == end) {
                slots[slot_count++] = child;
            }
            continue;
        }
        if (border.width() == layout.slot_width && border.height() <= layout.slot_height &&
            label_count < companion_slot_count) {
            labels[label_count++] = child;
            continue;
        }
        std::size_t lines = 0;
        if (line_count(child, lines) && lines == companion_slot_count) {
            composite_labels[composite_count++] = child;
            continue;
        }
        if (border.width() > layout.slot_width || border.height() > layout.slot_height ||
            border.width() <= 20 || border.height() <= 20) {
            if (!view.set_visible(false) || !view.set_handling_click(false)) {
                return false;
            }
        }
    }

    for (std::size_t index = 0; index < slot_count; ++index) {
        const bool active = (active_mask & static_cast<LONG>(1U << index)) != 0;
        const stock_widget_view view(slots[index]);
        if (!set_local_border(slots[index], 0, layout.slot_tops[index],
                layout.slot_width, layout.slot_height) ||
            (!active && !clear_inactive_slot(slots[index])) || !view.set_visible(true) ||
            !view.set_handling_click(active) ||
            !set_nested_labels_visible(slots[index], layout, false)) {
            return false;
        }
    }

    for (std::size_t index = 0; index < label_count; ++index) {
        stock_widget_border border{};
        const stock_widget_view view(labels[index]);
        if (!view.border(border) || !set_local_border(labels[index], 0,
                layout.slot_tops[index], layout.slot_width,
                static_cast<std::int16_t>(border.height())) ||
            !view.set_visible(mode == label_mode::top_level) ||
            !view.set_handling_click(false)) {
            return false;
        }
    }

    for (std::size_t index = 0; index < composite_count; ++index) {
        const std::uintptr_t labels_widget = composite_labels[index];
        const std::int32_t height =
            static_cast<std::int32_t>(layout.slot_tops[0]) + layout.slot_height;
        std::int16_t checked_height = 0;
        if (!checked_i16(height, checked_height) ||
            !set_local_border(labels_widget, 0, 0, layout.slot_width, checked_height)) {
            return false;
        }
        for (std::size_t line = 0; line < companion_slot_count; ++line) {
            if (!write_label_position(labels_widget, line, 7, layout.slot_tops[line])) {
                return false;
            }
        }
        const stock_widget_view view(labels_widget);
        if (!view.set_visible(mode == label_mode::composite) ||
            !view.set_handling_click(false)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool sync_layout() noexcept {
    const std::uintptr_t main_widget = resolve_stock_widget(main_widget_rva, 2U);
    const std::uintptr_t partner_widget = resolve_stock_widget(partner_widget_rva, 2U);
    const std::uintptr_t pet_widget = resolve_stock_widget(pet_widget_rva, 2U);
    const stock_widget_view main(main_widget);
    const stock_widget_view partner(partner_widget);
    const stock_widget_view pet(pet_widget);
    if (!main.live(true) || !partner.live(true) || !pet.live(true)) {
        return false;
    }

    stock_widget_border main_before{};
    stock_widget_border partner_before{};
    stock_widget_border pet_before{};
    std::uintptr_t main_parent = 0;
    if (!main.border(main_before) || !partner.border(partner_before) || !pet.border(pet_before) ||
        !main.parent(main_parent) || main_parent == 0) {
        return false;
    }

    grid_metrics metrics{};
    merged_layout layout{};
    if (!derive_grid_metrics(main_widget, partner_widget, pet_widget, metrics) ||
        !make_layout(main_before, metrics, layout)) {
        return false;
    }

    std::array<std::uintptr_t, maximum_children> main_children{};
    std::size_t main_child_count = 0;
    if (!main.children(main_children, main_child_count)) {
        return false;
    }

    if (!pet.reparent_to(main_widget, main_parent)) {
        return false;
    }
    if (!partner.reparent_to(main_widget, main_parent)) {
        (void)pet.reparent_to(main_parent, main_widget);
        return false;
    }
    if (!main.set_border(layout.main)) {
        return false;
    }
    if (layout.main_child_shift_x != 0 || layout.main_child_shift_y != 0) {
        for (std::size_t index = 0; index < main_child_count; ++index) {
            const std::uintptr_t child = main_children[index];
            if (child == 0 || child == partner_widget || child == pet_widget ||
                is_shortcut_label_overlay(child)) {
                continue;
            }
            std::uintptr_t parent = 0;
            if (stock_widget_view(child).parent(parent) && parent == main_widget &&
                !move_widget(child, layout.main_child_shift_x, layout.main_child_shift_y)) {
                return false;
            }
        }
    }

    const LONG pet_mask = ::InterlockedCompareExchange(&pet_slot_mask, 0, 0) & 0x7;
    const LONG partner_mask =
        ::InterlockedCompareExchange(&partner_slot_mask, 0, 0) & 0x7;
    if (!pet.set_visible(true) || !pet.set_handling_click(pet_mask != 0) ||
        !partner.set_visible(true) || !partner.set_handling_click(partner_mask != 0) ||
        !pet.set_border(layout.pet) || !partner.set_border(layout.partner) ||
        !sync_main_overlays(main_widget, layout) ||
        !sync_companion_column(pet_widget, layout, label_mode::top_level, pet_mask) ||
        !sync_companion_column(
            partner_widget, layout, label_mode::composite, partner_mask)) {
        return false;
    }
    return true;
}

} // namespace

void observe_companion_skill_bar_packet(std::string_view packet) noexcept {
    if (!feature_enabled(ipc::feature_id::companion_skill_bar) || packet.empty()) {
        return;
    }
    std::size_t cursor = 0;
    const std::string_view header = next_token(packet, cursor);
    if (header.empty()) {
        return;
    }
    if (header == "pski" || header == "dpski" || header == "petski") {
        (void)parse_slot_activity(packet, header);
        request_sync(state_settle_window_ms);
        return;
    }
    if (header == "sc_p" || header == "sc_n" || header == "sc_p_cts" ||
        header == "sc_p_stc") {
        request_sync(state_settle_window_ms);
        return;
    }
    if (header == "at" || header == "c_map" || header == "mapclear") {
        request_sync(layout_settle_window_ms);
    }
}

void sync_companion_skill_bar() noexcept {
    if (!feature_enabled(ipc::feature_id::companion_skill_bar) ||
        current_player_character_id() == 0) {
        return;
    }
    const ULONGLONG now = ::GetTickCount64();
    const LONG requested = ::InterlockedCompareExchange(&requested_generation, 0, 0);
    const LONG applied = ::InterlockedCompareExchange(&applied_generation, 0, 0);
    const LONG64 deadline = ::InterlockedCompareExchange64(&settle_deadline_ms, 0, 0);
    const bool settling = deadline != 0;
    if (requested == applied && !settling && now < next_maintenance_ms) {
        return;
    }
    if (now - last_sync_attempt_ms < minimum_sync_interval_ms) {
        return;
    }
    last_sync_attempt_ms = now;
    if (!sync_layout()) {
        if (companion_sync_failure_policy(
                now,
                deadline > 0 ? static_cast<ULONGLONG>(deadline) : 0U) ==
            companion_sync_failure_action::defer_to_maintenance) {
            // A packet may arrive while the stock widgets are being rebuilt, so
            // retain the short retry cadence only until that bounded settle
            // deadline. If the layout is still unavailable afterwards (or was
            // unavailable during the initial startup pass), consume this
            // generation and fall back to the one-second maintenance probe.
            // Leaving requested != applied here permanently retried the full
            // widget-tree walk every 15 ms on affected clients.
            ::InterlockedExchange(&applied_generation, requested);
            next_maintenance_ms = now + maintenance_interval_ms;
            if (deadline != 0) {
                (void)::InterlockedCompareExchange64(&settle_deadline_ms, 0, deadline);
            }
        }
        return;
    }
    ::InterlockedExchange(&applied_generation, requested);
    next_maintenance_ms = now + maintenance_interval_ms;
    if (deadline != 0 && now >= static_cast<ULONGLONG>(deadline)) {
        (void)::InterlockedCompareExchange64(&settle_deadline_ms, 0, deadline);
    }
}

void reset_companion_skill_bar() noexcept {
    ::InterlockedExchange(&pet_slot_mask, 0);
    ::InterlockedExchange(&partner_slot_mask, 0);
    ::InterlockedExchange(&requested_generation, 1);
    ::InterlockedExchange(&applied_generation, 0);
    ::InterlockedExchange64(&settle_deadline_ms, 0);
    last_sync_attempt_ms = 0;
    next_maintenance_ms = 0;
}

} // namespace arcane::agent
