#include "stock_widget_view.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstring>

#include "native_memory.hpp"

namespace arcane::agent {
namespace {

constexpr std::uintptr_t parent_offset = 0x08U;
constexpr std::uintptr_t border_offset = 0x10U;
constexpr std::uintptr_t visible_offset = 0x18U;
constexpr std::uintptr_t handling_click_offset = 0x19U;
constexpr std::uintptr_t children_offset = 0x20U;
constexpr std::uintptr_t list_items_offset = 0x04U;
constexpr std::uintptr_t list_length_offset = 0x08U;
constexpr std::uintptr_t list_capacity_offset = 0x0CU;
constexpr std::size_t maximum_children = 1024U;

struct child_list_view final {
    std::uintptr_t list = 0;
    std::uintptr_t items = 0;
    std::uint32_t length = 0;
    std::uint32_t capacity = 0;
};

[[nodiscard]] bool read_child_list(
    std::uintptr_t widget,
    bool writable,
    child_list_view& output) noexcept {
    output = {};
    if (!stock_widget_view(widget).live(writable)) {
        return false;
    }
    __try {
        output.list = *reinterpret_cast<const std::uintptr_t*>(widget + children_offset);
        if (output.list == 0) {
            return true;
        }
        if (!native_memory::has_access(output.list, 0x10U, writable)) {
            output = {};
            return false;
        }
        output.items = *reinterpret_cast<const std::uintptr_t*>(
            output.list + list_items_offset);
        output.length = *reinterpret_cast<const std::uint32_t*>(
            output.list + list_length_offset);
        output.capacity = *reinterpret_cast<const std::uint32_t*>(
            output.list + list_capacity_offset);
        if (output.length > output.capacity || output.capacity > maximum_children ||
            (output.capacity != 0 &&
                (output.items == 0 || !native_memory::has_access(
                    output.items,
                    static_cast<std::size_t>(output.capacity) * sizeof(std::uintptr_t),
                    writable)))) {
            output = {};
            return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        output = {};
        return false;
    }
}

[[nodiscard]] std::size_t count_child(
    const child_list_view& list,
    std::uintptr_t child) noexcept {
    if (list.list == 0 || list.length == 0) {
        return 0;
    }
    std::size_t count = 0;
    __try {
        const auto* items = reinterpret_cast<const std::uintptr_t*>(list.items);
        for (std::uint32_t index = 0; index < list.length; ++index) {
            count += items[index] == child ? 1U : 0U;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return maximum_children + 1U;
    }
    return count;
}

[[nodiscard]] bool remove_child_all(
    child_list_view& list,
    std::uintptr_t child) noexcept {
    if (list.list == 0 || list.length == 0) {
        return true;
    }
    __try {
        auto* items = reinterpret_cast<std::uintptr_t*>(list.items);
        std::uint32_t write = 0;
        for (std::uint32_t read = 0; read < list.length; ++read) {
            if (items[read] != child) {
                items[write++] = items[read];
            }
        }
        for (std::uint32_t index = write; index < list.length; ++index) {
            items[index] = 0;
        }
        *reinterpret_cast<std::uint32_t*>(list.list + list_length_offset) = write;
        list.length = write;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool append_child(
    child_list_view& list,
    std::uintptr_t child) noexcept {
    if (list.list == 0 || list.items == 0 || list.length >= list.capacity) {
        return false;
    }
    __try {
        reinterpret_cast<std::uintptr_t*>(list.items)[list.length] = child;
        ++list.length;
        *reinterpret_cast<std::uint32_t*>(list.list + list_length_offset) = list.length;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace

bool stock_widget_view::live(bool writable) const noexcept {
    // A widget is a heap object, so an address inside the image is never one, and
    // its class pointer and first virtual always resolve back into the image.
    // Without those two bounds this only asked "does this look like an object",
    // which a freed block answers yes to: the memory manager leaves the class
    // pointer alone until something reuses the block. Every caller here keeps a
    // widget pointer across frames, so the client tearing its UI down between two
    // passes is the normal case, not the exotic one - and the writes below would
    // land in whatever took the block over.
    if (native_memory::client_image_contains(address_) ||
        !native_memory::has_access(address_, 0x24U, writable)) {
        return false;
    }
    std::uintptr_t vtable = 0;
    std::uintptr_t first_virtual = 0;
    return native_memory::read_pointer(address_, vtable) &&
        native_memory::client_image_contains(vtable) &&
        native_memory::read_pointer(vtable, first_virtual) &&
        native_memory::client_image_contains(first_virtual) &&
        native_memory::has_access(first_virtual, 1U, false, true);
}

bool stock_widget_view::parent(std::uintptr_t& output) const noexcept {
    output = 0;
    if (!live()) {
        return false;
    }
    __try {
        output = *reinterpret_cast<const std::uintptr_t*>(address_ + parent_offset);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        output = 0;
        return false;
    }
}

bool stock_widget_view::border(stock_widget_border& output) const noexcept {
    output = {};
    if (!live()) {
        return false;
    }
    __try {
        std::memcpy(
            &output, reinterpret_cast<const void*>(address_ + border_offset), sizeof(output));
        return output.width() > 0 && output.height() > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        output = {};
        return false;
    }
}

bool stock_widget_view::visible(bool& output) const noexcept {
    output = false;
    if (!live()) {
        return false;
    }
    __try {
        output = *reinterpret_cast<const std::uint8_t*>(address_ + visible_offset) != 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        output = false;
        return false;
    }
}

bool stock_widget_view::handling_click(bool& output) const noexcept {
    output = false;
    if (!live()) {
        return false;
    }
    __try {
        output = *reinterpret_cast<const std::uint8_t*>(address_ + handling_click_offset) != 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        output = false;
        return false;
    }
}

bool stock_widget_view::children(
    std::span<std::uintptr_t> output,
    std::size_t& count) const noexcept {
    count = 0;
    if (!live()) {
        return false;
    }
    std::uintptr_t list = 0;
    __try {
        list = *reinterpret_cast<const std::uintptr_t*>(address_ + children_offset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (list == 0) {
        return true;
    }
    if (!native_memory::has_access(list, 0x10U, false)) {
        return false;
    }
    std::uintptr_t items = 0;
    std::uint32_t length = 0;
    std::uint32_t capacity = 0;
    __try {
        items = *reinterpret_cast<const std::uintptr_t*>(list + list_items_offset);
        length = *reinterpret_cast<const std::uint32_t*>(list + list_length_offset);
        capacity = *reinterpret_cast<const std::uint32_t*>(list + list_capacity_offset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (length > capacity || capacity > maximum_children || length > output.size() ||
        (length != 0 && (items == 0 || !native_memory::has_access(
            items, static_cast<std::size_t>(length) * sizeof(std::uintptr_t), false)))) {
        return false;
    }
    __try {
        if (length != 0) {
            std::memcpy(output.data(), reinterpret_cast<const void*>(items),
                static_cast<std::size_t>(length) * sizeof(std::uintptr_t));
        }
        count = length;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        count = 0;
        return false;
    }
}

bool stock_widget_view::reparent_to(
    std::uintptr_t new_parent,
    std::uintptr_t fallback_old_parent) const noexcept {
    if (!live(true) || !stock_widget_view(new_parent).live(true) ||
        address_ == new_parent) {
        return false;
    }

    std::uintptr_t current_parent = 0;
    if (!parent(current_parent)) {
        return false;
    }

    child_list_view destination{};
    if (!read_child_list(new_parent, true, destination) || destination.list == 0) {
        return false;
    }
    const std::size_t destination_count = count_child(destination, address_);
    if (destination_count > maximum_children ||
        destination.length - static_cast<std::uint32_t>(destination_count) >=
            destination.capacity) {
        return false;
    }
    if (current_parent == new_parent && destination_count == 1U) {
        return true;
    }

    child_list_view current{};
    if (current_parent != 0 && current_parent != new_parent &&
        !read_child_list(current_parent, true, current)) {
        return false;
    }
    child_list_view fallback{};
    if (fallback_old_parent != 0 && fallback_old_parent != current_parent &&
        fallback_old_parent != new_parent &&
        !read_child_list(fallback_old_parent, true, fallback)) {
        return false;
    }

    if (current_parent != 0 && current_parent != new_parent &&
        !remove_child_all(current, address_)) {
        return false;
    }
    if (fallback_old_parent != 0 && fallback_old_parent != current_parent &&
        fallback_old_parent != new_parent &&
        !remove_child_all(fallback, address_)) {
        return false;
    }
    if (!remove_child_all(destination, address_) ||
        !append_child(destination, address_)) {
        return false;
    }

    __try {
        *reinterpret_cast<std::uintptr_t*>(address_ + parent_offset) = new_parent;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool stock_widget_view::set_border(const stock_widget_border& value) const noexcept {
    if (!live(true) || value.width() <= 0 || value.height() <= 0) {
        return false;
    }
    __try {
        std::memcpy(reinterpret_cast<void*>(address_ + border_offset), &value, sizeof(value));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool stock_widget_view::set_visible(bool visible) const noexcept {
    if (!live(true)) {
        return false;
    }
    __try {
        auto* value = reinterpret_cast<std::uint8_t*>(address_ + visible_offset);
        const std::uint8_t desired = visible ? 1U : 0U;
        if (*value != desired) {
            *value = desired;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool stock_widget_view::set_handling_click(bool enabled) const noexcept {
    if (!live(true)) {
        return false;
    }
    __try {
        auto* value = reinterpret_cast<std::uint8_t*>(address_ + handling_click_offset);
        const std::uint8_t desired = enabled ? 1U : 0U;
        if (*value != desired) {
            *value = desired;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::uintptr_t resolve_stock_widget(
    std::uint32_t rva,
    std::size_t dereference_depth) noexcept {
    if (rva == 0 || dereference_depth == 0 || dereference_depth > 4) {
        return 0;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    std::uintptr_t current = base + rva;
    std::array<std::uintptr_t, 4> visited{};
    for (std::size_t depth = 0; depth < dereference_depth; ++depth) {
        if (std::find(visited.begin(), visited.begin() + depth, current) !=
                visited.begin() + depth) {
            return 0;
        }
        visited[depth] = current;
        std::uintptr_t next = 0;
        if (!native_memory::read_pointer(current, next)) {
            return 0;
        }
        current = next;
    }
    return current;
}

} // namespace arcane::agent
