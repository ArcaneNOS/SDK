#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include <arcane/ipc/protocol.hpp>
#include <arcane/ui/components.hpp>

namespace arcane::ui::wire {

inline constexpr std::size_t text_capacity = 160;
inline constexpr std::size_t records_per_batch = 4;
inline constexpr std::uint16_t batch_begin = 1U << 0U;
inline constexpr std::uint16_t batch_end = 1U << 1U;
inline constexpr std::uint16_t widget_visible = 1U << 0U;
inline constexpr std::uint16_t widget_enabled = 1U << 1U;

#pragma pack(push, 1)
struct widget_record final {
    widget_id id{};
    widget_id parent{};
    widget_kind kind{};
    std::uint16_t flags = 0;
    bounds rectangle{};
    std::uint32_t action = 0;
    std::uint32_t action_argument = 0;
    std::int32_t value = 0;
    std::int32_t maximum = 0;
    std::uint32_t resource_id = 0;
    std::uint32_t amount = 0;
    std::uint32_t visual_style = 0;
    std::uint32_t color = 0;
    std::uint8_t text_scale = 0;
    std::uint8_t text_font = 0;
    std::uint8_t text_effect = 0;
    std::uint8_t reserved = 0;
    std::array<sprite_rect, 3> sprite_states{};
    std::array<char, text_capacity> text{};
};

struct batch_header final {
    std::uint32_t generation = 0;
    std::uint32_t total_count = 0;
    std::uint32_t first_index = 0;
    std::uint16_t record_count = 0;
    std::uint16_t flags = 0;
};

struct diff_batch final {
    batch_header header{};
    std::array<widget_record, records_per_batch> records{};
};
#pragma pack(pop)

static_assert(std::is_trivially_copyable_v<widget_record>);
static_assert(std::is_trivially_copyable_v<diff_batch>);
static_assert(sizeof(diff_batch) <= ipc::max_payload_size);

[[nodiscard]] inline constexpr std::size_t encoded_size(std::size_t record_count) noexcept {
    return sizeof(batch_header) + record_count * sizeof(widget_record);
}

[[nodiscard]] inline bool decode(
    const ipc::command_payload& command,
    diff_batch& output) noexcept {
    if (command.type != ipc::command_type::apply_ui_diff ||
        command.data_size < sizeof(batch_header) ||
        command.data_size > command.data.size()) {
        return false;
    }

    batch_header header{};
    std::memcpy(&header, command.data.data(), sizeof(header));
    if (header.generation == 0 || header.record_count > records_per_batch ||
        header.total_count > 128 || header.first_index > header.total_count ||
        header.record_count > header.total_count - header.first_index ||
        command.data_size != encoded_size(header.record_count)) {
        return false;
    }
    if ((header.flags & batch_begin) != 0 && header.first_index != 0) {
        return false;
    }
    if ((header.flags & batch_end) != 0 &&
        header.first_index + header.record_count != header.total_count) {
        return false;
    }

    output = {};
    std::memcpy(&output, command.data.data(), command.data_size);
    for (std::size_t index = 0; index < output.header.record_count; ++index) {
        widget_record& record = output.records[index];
        record.text.back() = '\0';
        const auto kind = static_cast<std::uint16_t>(record.kind);
        if (record.id.slot == 0 || record.id.generation != header.generation ||
            kind < static_cast<std::uint16_t>(widget_kind::panel) ||
            kind > static_cast<std::uint16_t>(widget_kind::window) ||
            (record.parent.slot != 0 && record.parent.generation != header.generation)) {
            return false;
        }
    }
    return true;
}

} // namespace arcane::ui::wire
