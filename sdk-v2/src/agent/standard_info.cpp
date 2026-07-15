#include "standard_info.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <type_traits>

#include <arcane/contracts/standard_info_contract.hpp>
#include <arcane/contracts/tnt_native_contract.hpp>
#include <arcane/ipc/protocol.hpp>

#include "feature_gate.hpp"
#include "native_memory.hpp"
#include "stock_widget_view.hpp"
#include "tnt_native_api.hpp"

namespace arcane::agent {
namespace {

using namespace contracts::standard_info;

constexpr std::int16_t stock_width = 0x251;
constexpr std::int16_t desired_width = stock_width + 120;
constexpr std::int16_t left_grow = 40;
constexpr std::int16_t center_shift = 40;
constexpr std::int16_t center_grow = 116;
constexpr std::int16_t right_shift = center_shift + center_grow;
constexpr std::int16_t text_shift = center_shift + (center_grow / 2);

constexpr std::int16_t stock_left_x = 0x67;
constexpr std::int16_t stock_left_width = 0x85;
constexpr std::int16_t stock_center_x = 0xED;
constexpr std::int16_t stock_center_width = 0x8F;
constexpr std::int16_t stock_right_x = 0x17D;
constexpr std::int16_t stock_label_width = 0x233;
constexpr std::int16_t stock_middle_icon_x = 0xF3;
constexpr std::int16_t stock_resistance_right_x = 0x135;
constexpr std::int16_t middle_icon_inset = stock_middle_icon_x - stock_center_x;

constexpr std::int16_t stock_stat_x = 0x10D;
constexpr std::int16_t stock_indented_x = 0x102;
constexpr std::int16_t stock_bottom_left_x = 0x10A;
constexpr std::int16_t stock_bottom_right_x = 0x14C;
constexpr std::int16_t middle_text_min_x = 0x100;
constexpr std::int16_t middle_text_max_x = 0x190;

constexpr std::int16_t stock_left_text_x = 0x6D;
constexpr std::int16_t stock_left_text_alt_x = 0x6E;
constexpr std::int16_t stock_left_value_x = 0xBE;
constexpr std::int16_t stock_left_header_width = 0x7D;
constexpr std::int16_t stock_left_wide_width = 0x79;
constexpr std::int16_t stock_left_wide_alt_width = 0x7A;
constexpr std::int16_t stock_left_short_width = 0x41;
constexpr std::int16_t stock_left_value_width = 0x28;
constexpr std::int16_t stock_reputation_y = 0xB5;
constexpr std::int16_t stock_bottom_stats_min_y = 0x113;
constexpr std::int16_t stock_reputation_group_width = stock_left_wide_width;
constexpr std::int16_t stock_reputation_value_delta =
    stock_left_value_x - stock_left_text_x;

constexpr std::int16_t stock_partner_title_y = 0x32;
constexpr std::int16_t stock_partner_specialist_title_y = 0xAF;
constexpr std::int16_t stock_partner_agility_y = 0x143;
constexpr std::int16_t stock_pet_training_text_x = 0x187;
constexpr std::int16_t desired_pet_training_text_x = 0x222;
constexpr std::int16_t pet_training_text_width = 0x96;
constexpr std::int16_t pet_training_text_line_spacing = 0x0F;
constexpr std::array<std::int16_t, 10> pet_training_text_y{{
    0x37, 0x5F, 0x73, 0x87, 0xA0, 0xB4, 0xC8, 0xDC, 0xF0, 0x109,
}};

constexpr std::size_t journal_capacity = 768U;
constexpr std::size_t maximum_mutation_size = 16U;

#pragma pack(push, 1)
struct text_position final {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t px_per_line = 0;
    std::int16_t line_spacing = 0;
    std::uint32_t text = 0;
    std::uint8_t visible = 0;
    std::array<std::uint8_t, 3> padding{};
};

struct image_padding final {
    std::int16_t middle_width = 0;
    std::int16_t middle_height = 0;
    std::int16_t right_position = 0;
    std::int16_t bottom_position = 0;
    std::int16_t left_width = 0;
    std::int16_t top_height = 0;
    std::int16_t right_width = 0;
    std::int16_t bottom_height = 0;
};
#pragma pack(pop)

static_assert(sizeof(text_position) == 16U);
static_assert(sizeof(image_padding) == 16U);
static_assert(sizeof(stock_widget_border) == 8U);

struct mutation_entry final {
    std::uintptr_t address = 0;
    std::array<std::byte, maximum_mutation_size> original{};
    std::uint8_t size = 0;
};

class mutation_journal final {
public:
    [[nodiscard]] std::uintptr_t owner() const noexcept { return owner_; }

    void start(std::uintptr_t owner) noexcept {
        if (owner_ != owner) {
            clear();
            owner_ = owner;
        }
    }

    template <typename T>
    [[nodiscard]] bool remember(std::uintptr_t address) noexcept {
        static_assert(std::is_trivially_copyable_v<T>);
        static_assert(sizeof(T) <= maximum_mutation_size);
        if (!native_memory::has_access(address, sizeof(T), true)) {
            return false;
        }
        __try {
            for (std::size_t index = 0; index < count_; ++index) {
                if (entries_[index].address == address) {
                    return entries_[index].size == sizeof(T);
                }
            }
            if (count_ >= entries_.size()) {
                return false;
            }
            mutation_entry& entry = entries_[count_++];
            entry.address = address;
            entry.size = static_cast<std::uint8_t>(sizeof(T));
            std::memcpy(entry.original.data(), reinterpret_cast<const void*>(address), sizeof(T));
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    template <typename T>
    [[nodiscard]] bool write(std::uintptr_t address, const T& value) noexcept {
        static_assert(std::is_trivially_copyable_v<T>);
        static_assert(sizeof(T) <= maximum_mutation_size);
        if (!native_memory::has_access(address, sizeof(T), true)) {
            return false;
        }
        __try {
            if (std::memcmp(reinterpret_cast<const void*>(address), &value, sizeof(T)) == 0) {
                return true;
            }
            if (!remember<T>(address)) {
                return false;
            }
            std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(T));
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    void restore() noexcept {
        while (count_ != 0) {
            mutation_entry& entry = entries_[--count_];
            if (entry.address != 0 && entry.size != 0 &&
                native_memory::has_access(entry.address, entry.size, true)) {
                __try {
                    std::memcpy(
                        reinterpret_cast<void*>(entry.address),
                        entry.original.data(),
                        entry.size);
                } __except (EXCEPTION_EXECUTE_HANDLER) {
                }
            }
            entry = {};
        }
        owner_ = 0;
    }

    void clear() noexcept {
        for (std::size_t index = 0; index < count_; ++index) {
            entries_[index] = {};
        }
        count_ = 0;
        owner_ = 0;
    }

private:
    std::array<mutation_entry, journal_capacity> entries_{};
    std::size_t count_ = 0;
    std::uintptr_t owner_ = 0;
};

alignas(4) volatile LONG sync_running = 0;
mutation_journal journal{}; // UI-thread-owned while the dispatcher is installed.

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

[[nodiscard]] bool checked_add(std::int16_t value, std::int16_t delta, std::int16_t& output) noexcept {
    const std::int32_t result = static_cast<std::int32_t>(value) + delta;
    if (result < std::numeric_limits<std::int16_t>::min() ||
        result > std::numeric_limits<std::int16_t>::max()) {
        return false;
    }
    output = static_cast<std::int16_t>(result);
    return true;
}

[[nodiscard]] bool expected_manager(std::uintptr_t base, std::uintptr_t manager) noexcept {
    std::uintptr_t expected = 0;
    std::uintptr_t actual = 0;
    return manager != 0 &&
        native_memory::has_access(manager, manager_required_size, true) &&
        native_memory::read_pointer(base + manager_class_rva, expected) &&
        native_memory::read_pointer(manager, actual) && actual == expected;
}

[[nodiscard]] std::uintptr_t resolve_manager(std::uintptr_t base) noexcept {
    std::uintptr_t manager = 0;
    return native_memory::read_pointer(base + manager_global_rva, manager) &&
            expected_manager(base, manager)
        ? manager
        : 0;
}

[[nodiscard]] bool read_widget_field(
    std::uintptr_t manager,
    std::uint32_t offset,
    std::uintptr_t& widget) noexcept {
    widget = 0;
    return native_memory::read_pointer(manager + offset, widget) &&
        stock_widget_view(widget).live(true);
}

[[nodiscard]] bool read_widget_entry(
    std::uintptr_t manager,
    std::uint32_t offset,
    std::size_t index,
    std::uintptr_t& widget) noexcept {
    if (index > (std::numeric_limits<std::size_t>::max() - offset) / sizeof(std::uintptr_t)) {
        widget = 0;
        return false;
    }
    return read_widget_field(
        manager,
        offset + static_cast<std::uint32_t>(index * sizeof(std::uintptr_t)),
        widget);
}

[[nodiscard]] bool is_custom_panel(std::uintptr_t base, std::uintptr_t widget) noexcept {
    std::uintptr_t expected = 0;
    std::uintptr_t actual = 0;
    return native_memory::read_pointer(base + contracts::tnt::panel_class_rva, expected) &&
        native_memory::read_pointer(widget, actual) && actual == expected;
}

[[nodiscard]] bool mutate_border(
    std::uintptr_t base,
    std::uintptr_t widget,
    const stock_widget_border& desired,
    bool resize_panel_image) noexcept {
    stock_widget_border current{};
    if (!stock_widget_view(widget).border(current) || desired.width() <= 0 ||
        desired.height() <= 0) {
        return false;
    }
    if (std::memcmp(&current, &desired, sizeof(current)) == 0) {
        return true;
    }

    if (resize_panel_image && is_custom_panel(base, widget)) {
        image_padding padding{};
        if (!read_value(widget + custom_panel_image_padding_offset, padding)) {
            return false;
        }
        const std::int32_t width_delta = desired.width() - current.width();
        const std::int32_t height_delta = desired.height() - current.height();
        if (width_delta < std::numeric_limits<std::int16_t>::min() ||
            width_delta > std::numeric_limits<std::int16_t>::max() ||
            height_delta < std::numeric_limits<std::int16_t>::min() ||
            height_delta > std::numeric_limits<std::int16_t>::max()) {
            return false;
        }
        image_padding updated = padding;
        if (!checked_add(padding.middle_width, static_cast<std::int16_t>(width_delta), updated.middle_width) ||
            !checked_add(padding.right_position, static_cast<std::int16_t>(width_delta), updated.right_position) ||
            !checked_add(padding.middle_height, static_cast<std::int16_t>(height_delta), updated.middle_height) ||
            !checked_add(padding.bottom_position, static_cast<std::int16_t>(height_delta), updated.bottom_position) ||
            !journal.write(widget + custom_panel_image_padding_offset, updated)) {
            return false;
        }
    }
    if (!journal.remember<stock_widget_border>(widget + 0x10U)) {
        return false;
    }
    // The client caches window-frame geometry separately from the raw border.
    // Keep the journal for safe restoration, then notify the actual TNT widget
    // so its title bar and background are resized together with its children.
    return tnt_native::set_bounds(
        base,
        widget,
        {desired.left, desired.top, desired.width(), desired.height()});
}

[[nodiscard]] bool move_to_x(
    std::uintptr_t base,
    std::uintptr_t widget,
    std::int16_t desired_x) noexcept {
    stock_widget_border border{};
    if (!stock_widget_view(widget).border(border)) {
        return false;
    }
    const std::int32_t width = border.width();
    if (width <= 0 || width > std::numeric_limits<std::int16_t>::max()) {
        return false;
    }
    border.left = desired_x;
    const std::int32_t right = static_cast<std::int32_t>(desired_x) + width;
    if (right > std::numeric_limits<std::int16_t>::max()) {
        return false;
    }
    border.right = static_cast<std::int16_t>(right);
    return mutate_border(base, widget, border, false);
}

[[nodiscard]] bool shift_if_in_old_right_section(
    std::uintptr_t base,
    std::uintptr_t widget) noexcept {
    stock_widget_border border{};
    if (!stock_widget_view(widget).border(border)) {
        return false;
    }
    if (border.left < stock_right_x || border.left >= stock_right_x + right_shift) {
        return true;
    }
    return move_to_x(base, widget, static_cast<std::int16_t>(border.left + right_shift));
}

void shift_widget_array(
    std::uintptr_t base,
    std::uintptr_t manager,
    std::uint32_t offset,
    std::size_t count) noexcept {
    for (std::size_t index = 0; index < count; ++index) {
        std::uintptr_t widget = 0;
        if (read_widget_entry(manager, offset, index, widget)) {
            (void)shift_if_in_old_right_section(base, widget);
        }
    }
}

struct label_positions final {
    std::uintptr_t address = 0;
    std::size_t count = 0;
};

[[nodiscard]] bool read_label_positions(
    std::uintptr_t labels,
    label_positions& output) noexcept {
    output = {};
    std::uint16_t count = 0;
    std::uintptr_t positions = 0;
    if (!stock_widget_view(labels).live(true) ||
        !read_value(labels + label_line_count_offset, count) ||
        !native_memory::read_pointer(labels + label_positions_offset, positions) ||
        count > maximum_label_lines || (count != 0 &&
            !native_memory::has_access(
                positions,
                static_cast<std::size_t>(count) * sizeof(text_position),
                true))) {
        return false;
    }
    output.address = positions;
    output.count = count;
    return true;
}

[[nodiscard]] bool read_position(
    const label_positions& positions,
    std::size_t index,
    text_position& output) noexcept {
    return index < positions.count &&
        read_value(positions.address + index * sizeof(text_position), output);
}

[[nodiscard]] bool write_position(
    const label_positions& positions,
    std::size_t index,
    const text_position& value) noexcept {
    return index < positions.count &&
        journal.write(positions.address + index * sizeof(text_position), value);
}

void recenter_left_text(
    std::uintptr_t manager,
    std::uintptr_t labels) noexcept {
    std::uintptr_t left_panel = 0;
    std::uintptr_t stats_panel = 0;
    stock_widget_border left{};
    stock_widget_border stats{};
    if (!read_widget_field(manager, left_panel_offset, left_panel) ||
        !stock_widget_view(left_panel).border(left)) {
        return;
    }
    const bool has_stats = read_widget_field(manager, left_stats_panel_offset, stats_panel) &&
        stock_widget_view(stats_panel).border(stats);
    const std::int16_t desired_x = static_cast<std::int16_t>(left.left + 4);
    const std::int16_t desired_px = static_cast<std::int16_t>(left.width() - 8);
    const std::int16_t reputation_x = static_cast<std::int16_t>(
        left.left + ((left.width() - stock_reputation_group_width) / 2));
    const std::int16_t reputation_value_x =
        static_cast<std::int16_t>(reputation_x + stock_reputation_value_delta);
    const std::int16_t bottom_x = has_stats
        ? static_cast<std::int16_t>(stats.left + 4)
        : desired_x;
    const std::int16_t bottom_px = has_stats
        ? static_cast<std::int16_t>(stats.width() - 8)
        : desired_px;

    label_positions positions{};
    if (!read_label_positions(labels, positions)) {
        return;
    }
    for (std::size_t index = 0; index < positions.count; ++index) {
        text_position value{};
        if (!read_position(positions, index, value)) {
            continue;
        }
        bool changed = false;
        if ((value.x == stock_left_text_x || value.x == reputation_x) &&
            value.y == stock_reputation_y &&
            (value.px_per_line == stock_left_short_width ||
                value.px_per_line == stock_left_wide_width)) {
            value.x = reputation_x;
            changed = true;
        } else if ((value.x == stock_left_value_x || value.x == reputation_value_x) &&
            value.y == stock_reputation_y && value.px_per_line == stock_left_value_width) {
            value.x = reputation_value_x;
            changed = true;
        } else if (value.y >= stock_bottom_stats_min_y &&
            (value.x == stock_left_text_alt_x || value.x == bottom_x) &&
            (value.px_per_line == stock_left_wide_alt_width ||
                value.px_per_line == bottom_px)) {
            value.x = bottom_x;
            value.px_per_line = bottom_px;
            changed = true;
        } else if ((value.x == stock_left_text_x || value.x == stock_left_text_alt_x ||
                       value.x == desired_x) &&
            (value.px_per_line == stock_left_header_width ||
                value.px_per_line == stock_left_wide_width ||
                value.px_per_line == desired_px)) {
            value.x = desired_x;
            value.px_per_line = desired_px;
            changed = true;
        }
        if (changed) {
            (void)write_position(positions, index, value);
        }
    }
}

void recenter_mate_left_text(
    std::uintptr_t manager,
    std::uintptr_t labels) noexcept {
    std::uintptr_t left_panel = 0;
    stock_widget_border left{};
    label_positions positions{};
    if (!read_widget_field(manager, left_panel_offset, left_panel) ||
        !stock_widget_view(left_panel).border(left) ||
        !read_label_positions(labels, positions)) {
        return;
    }
    const std::int16_t desired_x = static_cast<std::int16_t>(left.left + 4);
    const std::int16_t desired_px = static_cast<std::int16_t>(left.width() - 8);
    for (std::size_t index = 0; index < positions.count; ++index) {
        text_position value{};
        if (read_position(positions, index, value) && value.x < middle_text_min_x &&
            (value.x != desired_x || value.px_per_line != desired_px)) {
            value.x = desired_x;
            value.px_per_line = desired_px;
            (void)write_position(positions, index, value);
        }
    }
}

void shift_middle_text(std::uintptr_t labels) noexcept {
    label_positions positions{};
    if (!read_label_positions(labels, positions)) {
        return;
    }
    bool stock_positions_present = false;
    for (std::size_t index = 0; index < positions.count; ++index) {
        text_position value{};
        if (read_position(positions, index, value) &&
            (value.x == stock_stat_x || value.x == stock_indented_x ||
                value.x == stock_bottom_left_x || value.x == stock_bottom_right_x)) {
            stock_positions_present = true;
            break;
        }
    }
    if (!stock_positions_present) {
        return;
    }
    for (std::size_t index = 0; index < positions.count; ++index) {
        text_position value{};
        if (read_position(positions, index, value) && value.x >= middle_text_min_x &&
            value.x <= middle_text_max_x) {
            value.x = static_cast<std::int16_t>(value.x + text_shift);
            (void)write_position(positions, index, value);
        }
    }
}

void align_pet_training_text(std::uintptr_t labels) noexcept {
    label_positions positions{};
    if (!read_label_positions(labels, positions)) {
        return;
    }
    for (std::size_t index = 0; index < positions.count; ++index) {
        text_position value{};
        if (!read_position(positions, index, value) ||
            std::find(pet_training_text_y.begin(), pet_training_text_y.end(), value.y) ==
                pet_training_text_y.end() ||
            value.px_per_line != pet_training_text_width ||
            value.line_spacing != pet_training_text_line_spacing) {
            continue;
        }
        const std::int16_t shifted_x =
            static_cast<std::int16_t>(stock_pet_training_text_x + text_shift);
        if (value.x == stock_pet_training_text_x || value.x == shifted_x) {
            value.x = desired_pet_training_text_x;
            (void)write_position(positions, index, value);
        }
    }
}

void pin_stat_icons(
    std::uintptr_t base,
    std::uintptr_t manager,
    std::uint32_t offset,
    std::size_t before_resistance,
    bool player) noexcept {
    std::uintptr_t center = 0;
    stock_widget_border center_border{};
    if (!read_widget_field(manager, center_panel_offset, center) ||
        !stock_widget_view(center).border(center_border)) {
        return;
    }
    const std::int16_t desired_x =
        static_cast<std::int16_t>(center_border.left + middle_icon_inset);
    for (std::size_t index = 0; index < before_resistance; ++index) {
        if ((player && (index == 2U || index == 5U)) || (!player && index == 2U)) {
            continue;
        }
        std::uintptr_t icon = 0;
        if (read_widget_entry(manager, offset, index, icon)) {
            (void)move_to_x(base, icon, desired_x);
        }
    }
    for (std::size_t index = before_resistance; index < before_resistance + 4U; ++index) {
        std::uintptr_t icon = 0;
        stock_widget_border border{};
        if (read_widget_entry(manager, offset, index, icon) &&
            stock_widget_view(icon).border(border) &&
            (border.left == stock_middle_icon_x || border.left == stock_resistance_right_x)) {
            (void)move_to_x(
                base,
                icon,
                static_cast<std::int16_t>(border.left + text_shift));
        }
    }
}

[[nodiscard]] bool group_bounds(
    std::uintptr_t manager,
    std::span<const std::size_t> indices,
    stock_widget_border& output) noexcept {
    output = {};
    bool found = false;
    for (const std::size_t index : indices) {
        std::uintptr_t panel = 0;
        stock_widget_border border{};
        if (!read_widget_entry(manager, partner_right_panels_offset, index, panel) ||
            !stock_widget_view(panel).border(border)) {
            continue;
        }
        if (!found) {
            output = border;
            found = true;
        } else {
            output.left = std::min(output.left, border.left);
            output.top = std::min(output.top, border.top);
            output.right = std::max(output.right, border.right);
            output.bottom = std::max(output.bottom, border.bottom);
        }
    }
    return found;
}

void align_partner_text(std::uintptr_t manager, std::uintptr_t labels) noexcept {
    constexpr std::array<std::size_t, 3> top_indices{0U, 1U, 8U};
    constexpr std::array<std::size_t, 3> bottom_indices{4U, 5U, 6U};
    constexpr std::array<std::size_t, 1> specialist_indices{7U};
    stock_widget_border top{};
    stock_widget_border bottom{};
    stock_widget_border specialist{};
    const bool has_top = group_bounds(manager, top_indices, top);
    const bool has_bottom = group_bounds(manager, bottom_indices, bottom);
    const bool has_specialist = group_bounds(manager, specialist_indices, specialist);

    label_positions positions{};
    if (!read_label_positions(labels, positions)) {
        return;
    }
    for (std::size_t index = 0; index < positions.count; ++index) {
        text_position value{};
        if (!read_position(positions, index, value)) {
            continue;
        }
        bool changed = false;
        if (value.y == stock_partner_title_y && has_top) {
            value.x = top.left;
            changed = true;
        } else if (value.y == stock_partner_specialist_title_y &&
            (has_top || has_specialist)) {
            value.x = has_top ? top.left : specialist.left;
            changed = true;
        } else if (value.y == stock_partner_agility_y && has_bottom &&
            value.px_per_line > 0) {
            value.x = static_cast<std::int16_t>(
                bottom.left + ((bottom.width() - value.px_per_line) / 2));
            changed = true;
        } else if (value.x == stock_stat_x || value.x == stock_indented_x ||
            value.x == stock_bottom_left_x || value.x == stock_bottom_right_x) {
            value.x = static_cast<std::int16_t>(value.x + text_shift);
            changed = true;
        }
        if (changed) {
            (void)write_position(positions, index, value);
        }
    }
}

void align_visible_icons(
    std::uintptr_t base,
    std::uintptr_t manager,
    std::uint32_t icon_offset,
    std::size_t icon_count,
    std::span<const std::size_t> panel_indices,
    bool center) noexcept {
    if (panel_indices.empty() || panel_indices.size() > 3U) {
        return;
    }
    std::array<stock_widget_border, 3> panels{};
    std::array<bool, 3> used{};
    std::size_t panel_count = 0;
    for (const std::size_t panel_index : panel_indices) {
        std::uintptr_t panel = 0;
        stock_widget_border border{};
        if (read_widget_entry(manager, partner_right_panels_offset, panel_index, panel) &&
            stock_widget_view(panel).border(border) && panel_count < panels.size()) {
            panels[panel_count++] = border;
        }
    }
    for (std::size_t index = 0; index < icon_count && panel_count != 0; ++index) {
        std::uintptr_t icon = 0;
        stock_widget_border icon_border{};
        bool visible = false;
        if (!read_widget_entry(manager, icon_offset, index, icon) ||
            !stock_widget_view(icon).visible(visible) || !visible ||
            !stock_widget_view(icon).border(icon_border)) {
            continue;
        }
        std::size_t best = panel_count;
        std::int64_t best_distance = std::numeric_limits<std::int64_t>::max();
        for (std::size_t panel = 0; panel < panel_count; ++panel) {
            if (used[panel]) {
                continue;
            }
            const std::int64_t dx =
                static_cast<std::int64_t>(icon_border.left) - panels[panel].left;
            const std::int64_t dy =
                static_cast<std::int64_t>(icon_border.top) - panels[panel].top;
            const std::int64_t distance = (dx * dx) + (dy * dy);
            if (distance < best_distance) {
                best_distance = distance;
                best = panel;
            }
        }
        if (best == panel_count) {
            continue;
        }
        used[best] = true;
        const std::int16_t desired_x = center
            ? static_cast<std::int16_t>(
                  panels[best].left + ((panels[best].width() - icon_border.width()) / 2))
            : panels[best].left;
        (void)move_to_x(base, icon, desired_x);
    }
}

void center_partner_dropdown(
    std::uintptr_t base,
    std::uintptr_t manager) noexcept {
    std::uintptr_t container = 0;
    if (!read_widget_field(manager, left_stats_panel_offset, container) &&
        !read_widget_field(manager, left_panel_offset, container)) {
        return;
    }
    std::uintptr_t anchor = 0;
    std::uintptr_t arrow = 0;
    stock_widget_border container_border{};
    stock_widget_border anchor_border{};
    stock_widget_border arrow_border{};
    if (!read_widget_entry(manager, partner_dropdown_buttons_offset, 0, anchor) ||
        !stock_widget_view(container).border(container_border) ||
        !stock_widget_view(anchor).border(anchor_border)) {
        return;
    }
    const bool has_arrow = read_widget_field(manager, partner_dropdown_arrow_offset, arrow) &&
        stock_widget_view(arrow).border(arrow_border);
    const std::int16_t gap = has_arrow
        ? static_cast<std::int16_t>(arrow_border.left - anchor_border.right)
        : 0;
    const std::int16_t arrow_width = has_arrow
        ? static_cast<std::int16_t>(arrow_border.width())
        : 0;
    const std::int16_t total = static_cast<std::int16_t>(
        anchor_border.width() + gap + arrow_width);
    const std::int16_t desired_anchor = static_cast<std::int16_t>(
        container_border.left + ((container_border.width() - total) / 2));
    for (std::size_t index = 0; index < partner_dropdown_count; ++index) {
        std::uintptr_t button = 0;
        stock_widget_border button_border{};
        if (read_widget_entry(manager, partner_dropdown_buttons_offset, index, button) &&
            stock_widget_view(button).border(button_border)) {
            const std::int16_t relative = static_cast<std::int16_t>(
                button_border.left - anchor_border.left);
            (void)move_to_x(
                base,
                button,
                static_cast<std::int16_t>(desired_anchor + relative));
        }
    }
    if (has_arrow) {
        (void)move_to_x(
            base,
            arrow,
            static_cast<std::int16_t>(
                desired_anchor + anchor_border.width() + gap));
    }
}

[[nodiscard]] bool validate_layout(
    std::uintptr_t manager,
    stock_widget_border& root,
    std::uintptr_t& left_panel,
    std::uintptr_t& center_panel,
    std::uintptr_t& right_panel) noexcept {
    stock_widget_border left{};
    stock_widget_border center{};
    stock_widget_border right{};
    if (!stock_widget_view(manager).border(root) ||
        !read_widget_field(manager, left_panel_offset, left_panel) ||
        !read_widget_field(manager, center_panel_offset, center_panel) ||
        !read_widget_field(manager, right_panel_offset, right_panel) ||
        !stock_widget_view(left_panel).border(left) ||
        !stock_widget_view(center_panel).border(center) ||
        !stock_widget_view(right_panel).border(right)) {
        return false;
    }
    return root.width() >= stock_width - 16 && root.width() <= desired_width + 16 &&
        root.height() >= 128 && root.height() <= 1024 &&
        left.left >= stock_left_x - 8 && left.left <= stock_left_x + 8 &&
        left.width() >= stock_left_width - 16 &&
        left.width() <= stock_left_width + left_grow + 16 &&
        center.left >= stock_center_x - 8 &&
        center.left <= stock_center_x + center_shift + 8 &&
        center.width() >= stock_center_width - 16 &&
        center.width() <= stock_center_width + center_grow + 16 &&
        right.left >= stock_right_x - 8 &&
        right.left <= stock_right_x + right_shift + 8;
}

void resize_outer_chrome(
    std::uintptr_t base,
    std::uintptr_t manager,
    const stock_widget_border& root) noexcept {
    std::array<std::uintptr_t, maximum_children> children{};
    std::size_t count = 0;
    if (!stock_widget_view(manager).children(children, count)) {
        return;
    }
    const std::int16_t bottom_band = static_cast<std::int16_t>(root.height() - 64);
    for (std::size_t index = 0; index < count; ++index) {
        stock_widget_border border{};
        if (!stock_widget_view(children[index]).border(border)) {
            continue;
        }
        const std::int16_t right_gap = static_cast<std::int16_t>(stock_width - border.right);
        if (right_gap < 0 || right_gap > 16) {
            continue;
        }
        const bool top = border.left <= 4 && border.top <= 4 &&
            border.height() <= 24 && border.width() >= stock_width - 16;
        const bool bottom = border.top >= bottom_band && border.height() > 0 &&
            border.height() <= 48 && border.width() >= stock_width / 2 &&
            border.right >= stock_width - 16;
        if (!top && !bottom) {
            continue;
        }
        border.right = static_cast<std::int16_t>(desired_width - right_gap);
        (void)mutate_border(base, children[index], border, true);
    }
}

void resize_core_layout(
    std::uintptr_t base,
    std::uintptr_t manager,
    const stock_widget_border& original_root,
    std::uintptr_t left_panel,
    std::uintptr_t center_panel,
    std::uintptr_t right_panel) noexcept {
    resize_outer_chrome(base, manager, original_root);

    stock_widget_border root = original_root;
    const std::int16_t root_delta = static_cast<std::int16_t>(
        std::max<std::int32_t>(0, desired_width - root.width()));
    if (root_delta != 0) {
        root.right = static_cast<std::int16_t>(root.left + desired_width);
        (void)mutate_border(base, manager, root, false);
        for (const std::uint32_t offset : {close_button_offset, question_button_offset}) {
            std::uintptr_t button = 0;
            stock_widget_border border{};
            if (read_widget_field(manager, offset, button) &&
                stock_widget_view(button).border(border)) {
                (void)move_to_x(
                    base,
                    button,
                    static_cast<std::int16_t>(border.left + root_delta));
            }
        }
    }

    stock_widget_border left{};
    if (stock_widget_view(left_panel).border(left)) {
        left.right = static_cast<std::int16_t>(left.left + stock_left_width + left_grow);
        (void)mutate_border(base, left_panel, left, true);
    }
    stock_widget_border center{};
    if (stock_widget_view(center_panel).border(center)) {
        center.left = stock_center_x + center_shift;
        center.right = static_cast<std::int16_t>(
            center.left + stock_center_width + center_grow);
        (void)mutate_border(base, center_panel, center, true);
    }
    (void)move_to_x(base, right_panel, stock_right_x + right_shift);

    if (stock_widget_view(left_panel).border(left)) {
        const std::int16_t strip_x = static_cast<std::int16_t>(left.left + 2);
        const std::int16_t strip_width = static_cast<std::int16_t>(left.width() - 4);
        for (std::size_t index = 0; index < header_widget_count; ++index) {
            std::uintptr_t header = 0;
            stock_widget_border border{};
            if (read_widget_entry(manager, header_widgets_offset, index, header) &&
                stock_widget_view(header).border(border)) {
                border.left = strip_x;
                border.right = static_cast<std::int16_t>(strip_x + strip_width);
                (void)mutate_border(base, header, border, false);
            }
        }
        std::uintptr_t stats = 0;
        stock_widget_border border{};
        if (read_widget_field(manager, left_stats_panel_offset, stats) &&
            stock_widget_view(stats).border(border)) {
            border.left = static_cast<std::int16_t>(left.left + 3);
            border.right = static_cast<std::int16_t>(left.right - 3);
            border.bottom = static_cast<std::int16_t>(left.bottom - 1);
            (void)mutate_border(base, stats, border, true);
        }
    }

    for (const std::uint32_t offset : {
             colored_labels_offset,
             player_labels_offset,
             partner_labels_offset,
             pet_labels_offset}) {
        std::uintptr_t labels = 0;
        stock_widget_border border{};
        if (read_widget_field(manager, offset, labels) &&
            stock_widget_view(labels).border(border) &&
            border.width() < stock_label_width + 120) {
            border.right = static_cast<std::int16_t>(border.left + stock_label_width + 120);
            (void)mutate_border(base, labels, border, false);
        }
    }
}

void reconcile_character_layout(
    std::uintptr_t base,
    std::uintptr_t manager) noexcept {
    shift_widget_array(base, manager, equipment_widgets_offset, equipment_widget_count);
    for (const std::uint32_t offset : {first_sp_glow_offset, second_sp_glow_offset}) {
        std::uintptr_t widget = 0;
        if (read_widget_field(manager, offset, widget)) {
            (void)shift_if_in_old_right_section(base, widget);
        }
    }

    std::uintptr_t colored = 0;
    if (read_widget_field(manager, colored_labels_offset, colored)) {
        recenter_left_text(manager, colored);
    }
    std::uintptr_t player = 0;
    if (read_widget_field(manager, player_labels_offset, player)) {
        recenter_left_text(manager, player);
        shift_middle_text(player);
    }
    pin_stat_icons(base, manager, player_stat_icons_offset, 11U, true);
}

void reconcile_companion_layout(
    std::uintptr_t base,
    std::uintptr_t manager) noexcept {
    constexpr std::array<std::pair<std::uint32_t, std::size_t>, 12> arrays{{
        {partner_equipment_icons_offset, 2U},
        {partner_top_widgets_offset, 6U},
        {partner_equipment_panels_offset, 2U},
        {partner_lower_right_icons_offset, 36U},
        {partner_right_panels_offset, 10U},
        {partner_specialist_icons_offset, 12U},
        {partner_right_value_labels_offset, 2U},
        {partner_right_column_icons_offset, 24U},
        {partner_right_buttons_offset, 36U},
        {partner_lower_right_buttons_offset, 36U},
        {partner_upper_right_icons_offset, 24U},
        {partner_skill_icons_offset, 24U},
    }};
    for (const auto& [offset, count] : arrays) {
        shift_widget_array(base, manager, offset, count);
    }

    std::uintptr_t partner = 0;
    if (read_widget_field(manager, partner_labels_offset, partner)) {
        recenter_mate_left_text(manager, partner);
        align_partner_text(manager, partner);
    }
    std::uintptr_t pet = 0;
    if (read_widget_field(manager, pet_labels_offset, pet)) {
        recenter_mate_left_text(manager, pet);
        shift_middle_text(pet);
        align_pet_training_text(pet);
    }
    pin_stat_icons(base, manager, partner_stat_icons_offset, 8U, false);
    pin_stat_icons(base, manager, pet_stat_icons_offset, 8U, false);

    constexpr std::array<std::size_t, 2> equipment_panels{0U, 1U};
    constexpr std::array<std::size_t, 2> resistance_panels{2U, 3U};
    constexpr std::array<std::size_t, 2> right_panels{8U, 9U};
    constexpr std::array<std::size_t, 3> skill_panels{4U, 5U, 6U};
    constexpr std::array<std::size_t, 1> specialist_panel{7U};
    align_visible_icons(
        base, manager, partner_upper_right_icons_offset, 24U, equipment_panels, false);
    align_visible_icons(
        base, manager, partner_skill_icons_offset, 24U, resistance_panels, false);
    align_visible_icons(
        base, manager, partner_right_column_icons_offset, 24U, right_panels, false);
    align_visible_icons(
        base, manager, partner_lower_right_icons_offset, 36U, skill_panels, false);
    align_visible_icons(
        base, manager, partner_specialist_icons_offset, 12U, specialist_panel, true);
    center_partner_dropdown(base, manager);
}

void reconcile_layout(std::uintptr_t base, std::uintptr_t manager) noexcept {
    stock_widget_border root{};
    std::uintptr_t left = 0;
    std::uintptr_t center = 0;
    std::uintptr_t right = 0;
    if (!validate_layout(manager, root, left, center, right)) {
        return;
    }
    resize_core_layout(base, manager, root, left, center, right);
    reconcile_character_layout(base, manager);
    reconcile_companion_layout(base, manager);
}

class sync_guard final {
public:
    ~sync_guard() noexcept { ::InterlockedExchange(&sync_running, 0); }
};

} // namespace

void sync_standard_info_ui() noexcept {
    if (::InterlockedExchange(&sync_running, 1) != 0) {
        return;
    }
    const sync_guard guard{};
    (void)guard;

    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return;
    }
    const std::uintptr_t manager = resolve_manager(base);
    if (!feature_enabled(ipc::feature_id::standard_info)) {
        if (manager != 0 && journal.owner() == manager) {
            journal.restore();
        } else {
            journal.clear();
        }
        return;
    }
    if (manager == 0) {
        journal.clear();
        return;
    }
    // Reconcile while the stock form is still hidden. Gating this on the
    // visibility bit made the first open render at the old size and visibly
    // jump one dispatcher tick later.
    journal.start(manager);
    reconcile_layout(base, manager);
}

void reset_standard_info() noexcept {
    journal.clear();
    ::InterlockedExchange(&sync_running, 0);
}

} // namespace arcane::agent
