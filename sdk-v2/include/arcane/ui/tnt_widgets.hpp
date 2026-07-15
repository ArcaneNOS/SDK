#pragma once

#include <cstdint>
#include <string>
#include <utility>

#include <arcane/ui/components.hpp>

namespace arcane::ui {
namespace detail {

template <typename State>
[[nodiscard]] widget_id add_widget(
    tree& owner,
    widget_id parent,
    widget_kind kind,
    bounds rectangle,
    State state,
    bool visible,
    bool enabled) {
    return owner.add(component{
        {}, parent, kind, rectangle, visible, enabled, 0,
        component_state{std::move(state)}});
}

} // namespace detail

class TntPanel final {
public:
    [[nodiscard]] static widget_id create(
        tree& owner,
        widget_id parent,
        bounds rectangle,
        bool visible = true,
        panel_skin skin = panel_skin::frame,
        std::uint32_t tint = 0,
        std::uint32_t metadata = 0) {
        return detail::add_widget(
            owner, parent, widget_kind::panel, rectangle,
            panel{skin, tint, metadata}, visible, true);
    }
};

class TntWindow final {
public:
    [[nodiscard]] static widget_id create(
        tree& owner,
        widget_id parent,
        bounds rectangle,
        std::string title,
        bool visible = true,
        std::uint32_t close_action = 0) {
        const widget_id window_id = detail::add_widget(
            owner, parent, widget_kind::window, rectangle,
            window{title}, visible, true);
        (void)detail::add_widget(
            owner, window_id, widget_kind::label,
            bounds{8, 5, rectangle.width > 48 ? rectangle.width - 48 : rectangle.width, 20},
            label{std::move(title), 0, label_style{0xFFFFFFFFU, 2, 4, 1}}, visible, false);
        if (close_action != 0) {
            (void)detail::add_widget(
                owner, window_id, widget_kind::graphic_button,
                bounds{rectangle.width - 24, 4, 20, 20},
                graphic_button{0, close_action, button_skin::window_close},
                visible, true);
        }
        return window_id;
    }
};

class TntLabel final {
public:
    [[nodiscard]] static widget_id create(
        tree& owner,
        widget_id parent,
        bounds rectangle,
        std::string text,
        bool visible = true,
        std::uint32_t metadata = 0,
        label_style style = {}) {
        return detail::add_widget(
            owner, parent, widget_kind::label, rectangle,
            label{std::move(text), metadata, style}, visible, false);
    }
};

class TntButton final {
public:
    [[nodiscard]] static widget_id create(
        tree& owner,
        widget_id parent,
        bounds rectangle,
        std::string text,
        std::uint32_t action,
        bool enabled = true,
        bool visible = true,
        button_skin skin = button_skin::native_standard,
        std::uint32_t action_argument = 0) {
        return detail::add_widget(
            owner, parent, widget_kind::text_button, rectangle,
            text_button{std::move(text), action, action_argument, skin}, visible, enabled);
    }
};

class TntGraphicButton final {
public:
    [[nodiscard]] static widget_id create(
        tree& owner,
        widget_id parent,
        bounds rectangle,
        std::uint32_t image_id,
        std::uint32_t action,
        bool enabled = true,
        bool visible = true,
        button_skin skin = button_skin::none) {
        return detail::add_widget(
            owner, parent, widget_kind::graphic_button, rectangle,
            graphic_button{image_id, action, skin}, visible, enabled);
    }
};

class TntIconButton final {
public:
    [[nodiscard]] static widget_id create(
        tree& owner,
        widget_id parent,
        bounds rectangle,
        std::uint32_t image_sheet,
        std::array<sprite_rect, 3> states,
        std::uint32_t action,
        bool enabled = true,
        bool visible = true) {
        return detail::add_widget(
            owner, parent, widget_kind::icon_button, rectangle,
            icon_button{image_sheet, states, action}, visible, enabled);
    }
};

class TntGauge final {
public:
    [[nodiscard]] static widget_id create(
        tree& owner,
        widget_id parent,
        bounds rectangle,
        std::int32_t value,
        std::int32_t maximum,
        bool visible = true) {
        return detail::add_widget(
            owner, parent, widget_kind::gauge, rectangle,
            gauge{value, maximum}, visible, true);
    }
};

class TntIconSlot final {
public:
    [[nodiscard]] static widget_id create(
        tree& owner,
        widget_id parent,
        bounds rectangle,
        std::uint32_t item_vnum,
        std::uint32_t amount,
        bool visible = true) {
        return detail::add_widget(
            owner, parent, widget_kind::icon_slot, rectangle,
            icon_slot{item_vnum, amount, slot_content_kind::item}, visible, true);
    }
};

class TntBuffSlot final {
public:
    [[nodiscard]] static widget_id create(
        tree& owner,
        widget_id parent,
        bounds rectangle,
        std::uint32_t buff_card_id,
        bool visible = true) {
        return detail::add_widget(
            owner, parent, widget_kind::icon_slot, rectangle,
            icon_slot{buff_card_id, 0, slot_content_kind::buff_card},
            visible, true);
    }
};

} // namespace arcane::ui
