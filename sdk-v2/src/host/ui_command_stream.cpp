#include "ui_command_stream.hpp"

#include <algorithm>
#include <cstring>
#include <string_view>
#include <type_traits>
#include <variant>

#include <arcane/ui/wire.hpp>

namespace arcane::host {
namespace {

void copy_text(std::array<char, ui::wire::text_capacity>& destination, std::string_view text) noexcept {
    const std::size_t count = std::min(text.size(), destination.size() - 1);
    if (count != 0) {
        std::memcpy(destination.data(), text.data(), count);
    }
    destination[count] = '\0';
}

[[nodiscard]] ui::wire::widget_record encode_component(const ui::component& component) noexcept {
    ui::wire::widget_record record{};
    record.id = component.id;
    record.parent = component.parent;
    record.kind = component.kind;
    record.flags =
        (component.visible ? ui::wire::widget_visible : 0U) |
        (component.enabled ? ui::wire::widget_enabled : 0U);
    record.reserved = component.visibility_group;
    record.rectangle = component.rectangle;

    std::visit(
        [&record](const auto& state) noexcept {
            using state_type = std::decay_t<decltype(state)>;
            if constexpr (std::is_same_v<state_type, ui::panel>) {
                record.visual_style = static_cast<std::uint32_t>(state.skin);
                record.color = state.tint;
                record.resource_id = state.metadata;
            } else if constexpr (std::is_same_v<state_type, ui::window>) {
                copy_text(record.text, state.title);
            } else if constexpr (std::is_same_v<state_type, ui::label>) {
                copy_text(record.text, state.text);
                record.resource_id = state.metadata;
                record.color = state.style.color;
                record.text_scale = state.style.scale;
                record.text_font = state.style.font;
                record.text_effect = state.style.effect;
            } else if constexpr (std::is_same_v<state_type, ui::text_button>) {
                copy_text(record.text, state.text);
                record.action = state.action;
                record.action_argument = state.action_argument;
                record.visual_style = static_cast<std::uint32_t>(state.skin);
            } else if constexpr (std::is_same_v<state_type, ui::graphic_button>) {
                record.resource_id = state.image_id;
                record.action = state.action;
                record.visual_style = static_cast<std::uint32_t>(state.skin);
            } else if constexpr (std::is_same_v<state_type, ui::icon_button>) {
                record.resource_id = state.image_sheet;
                record.sprite_states = state.states;
                record.action = state.action;
            } else if constexpr (std::is_same_v<state_type, ui::gauge>) {
                record.value = state.value;
                record.maximum = state.maximum;
            } else if constexpr (std::is_same_v<state_type, ui::icon_slot>) {
                record.resource_id = state.resource_id;
                record.amount = state.amount;
                record.visual_style = static_cast<std::uint32_t>(state.content_kind);
            }
        },
        component.state);
    return record;
}

} // namespace

bool send_ui_tree(
    pipe_server& pipe,
    std::uint64_t& sequence,
    ipc::feature_id feature,
    const ui::tree& tree) noexcept {
    const auto& components = tree.components();
    if (components.size() > 128 || tree.generation() == 0) {
        return false;
    }

    std::size_t first = 0;
    do {
        const std::size_t count = std::min(
            components.size() - first,
            ui::wire::records_per_batch);
        ui::wire::diff_batch batch{};
        batch.header.generation = tree.generation();
        batch.header.total_count = static_cast<std::uint32_t>(components.size());
        batch.header.first_index = static_cast<std::uint32_t>(first);
        batch.header.record_count = static_cast<std::uint16_t>(count);
        if (first == 0) {
            batch.header.flags |= ui::wire::batch_begin;
        }
        if (first + count == components.size()) {
            batch.header.flags |= ui::wire::batch_end;
        }
        for (std::size_t index = 0; index < count; ++index) {
            batch.records[index] = encode_component(components[first + index]);
        }

        ipc::command_payload command{};
        command.type = ipc::command_type::apply_ui_diff;
        command.feature = feature;
        command.data_size = static_cast<std::uint32_t>(ui::wire::encoded_size(count));
        std::memcpy(command.data.data(), &batch, command.data_size);
        if (pipe.send(ipc::message_type::command, sequence++, command) !=
            ipc::io_result::success) {
            return false;
        }
        first += count;
    } while (first < components.size());
    return true;
}

} // namespace arcane::host
