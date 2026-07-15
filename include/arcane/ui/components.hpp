#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace arcane::ui {

enum class widget_kind : std::uint16_t {
    panel = 1,
    label,
    text_button,
    graphic_button,
    icon_button,
    gauge,
    icon_slot,
    window,
};

struct widget_id final {
    std::uint32_t slot = 0;
    std::uint32_t generation = 0;

    friend bool operator==(const widget_id&, const widget_id&) = default;
};

struct bounds final {
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;
};

struct sprite_rect final {
    std::uint16_t x = 0;
    std::uint16_t y = 0;
    std::uint16_t width = 0;
    std::uint16_t height = 0;
};

enum class panel_skin : std::uint32_t {
    frame = 0,
    body = 1,
    row = 2,
};

enum class button_skin : std::uint32_t {
    none = 0,
    window_close = 1,
    native_standard = 2,
    tab_active = 3,
    tab_inactive = 4,
    navigation_active = 5,
    navigation_inactive = 6,
    specialist_active = 7,
    specialist_inactive = 8,
    specialist_locked = 9,
    upgrade_booster_idle = 10,
    upgrade_booster_active = 11,
    upgrade_booster_disabled = 12,
    title_favorite_unchecked = 13,
    title_favorite_checked = 14,
    postbox_header = 15,
};

struct label_style final {
    std::uint32_t color = 0;
    std::uint8_t scale = 0;
    std::uint8_t font = 0;
    std::uint8_t effect = 0;
};

struct panel final {
    panel_skin skin = panel_skin::frame;
    std::uint32_t tint = 0;
    std::uint32_t metadata = 0;
};
struct window final { std::string title; };
struct label final {
    std::string text;
    std::uint32_t metadata = 0;
    label_style style{};
};
struct text_button final {
    std::string text;
    std::uint32_t action = 0;
    std::uint32_t action_argument = 0;
    button_skin skin = button_skin::native_standard;
};
struct graphic_button final {
    std::uint32_t image_id = 0;
    std::uint32_t action = 0;
    button_skin skin = button_skin::none;
};
struct icon_button final {
    std::uint32_t image_sheet = 0;
    std::array<sprite_rect, 3> states{};
    std::uint32_t action = 0;
};
struct gauge final { std::int32_t value = 0; std::int32_t maximum = 0; };
enum class slot_content_kind : std::uint32_t {
    item = 0,
    buff_card = 1,
    static_sprite = 2,
};
struct icon_slot final {
    std::uint32_t resource_id = 0;
    std::uint32_t amount = 0;
    slot_content_kind content_kind = slot_content_kind::item;
};

using component_state = std::variant<
    panel,
    window,
    label,
    text_button,
    graphic_button,
    icon_button,
    gauge,
    icon_slot>;

struct component final {
    widget_id id{};
    widget_id parent{};
    widget_kind kind{};
    bounds rectangle{};
    bool visible = true;
    bool enabled = true;
    // Zero means always visible. Non-zero values are interpreted by the
    // in-client renderer as mutually exclusive local view groups (tabs).
    std::uint8_t visibility_group = 0;
    component_state state = panel{};
};

class tree final {
public:
    explicit tree(std::uint32_t generation = 1) noexcept : generation_(generation) {}

    widget_id add(component value) {
        value.id = widget_id{next_slot_++, generation_};
        const widget_id result = value.id;
        components_.push_back(std::move(value));
        return result;
    }

    void clear() noexcept {
        components_.clear();
        next_slot_ = 1;
        ++generation_;
        if (generation_ == 0) {
            generation_ = 1;
        }
    }

    [[nodiscard]] const std::vector<component>& components() const noexcept { return components_; }
    [[nodiscard]] std::vector<component>& components() noexcept { return components_; }
    [[nodiscard]] std::uint32_t generation() const noexcept { return generation_; }

    [[nodiscard]] component* find(widget_id id) noexcept {
        if (id.generation != generation_ || id.slot == 0) {
            return nullptr;
        }
        const auto found = std::find_if(
            components_.begin(), components_.end(),
            [id](const component& value) { return value.id == id; });
        return found == components_.end() ? nullptr : &*found;
    }

    [[nodiscard]] const component* find(widget_id id) const noexcept {
        return const_cast<tree*>(this)->find(id);
    }

    [[nodiscard]] bool set_visible(widget_id id, bool visible) noexcept {
        component* value = find(id);
        if (value == nullptr) {
            return false;
        }
        value->visible = visible;
        return true;
    }

    [[nodiscard]] bool set_enabled(widget_id id, bool enabled) noexcept {
        component* value = find(id);
        if (value == nullptr) {
            return false;
        }
        value->enabled = enabled;
        return true;
    }

    [[nodiscard]] bool set_visibility_group(widget_id id, std::uint8_t group) noexcept {
        component* value = find(id);
        if (value == nullptr) {
            return false;
        }
        value->visibility_group = group;
        return true;
    }

private:
    std::vector<component> components_;
    std::uint32_t next_slot_ = 1;
    std::uint32_t generation_ = 1;
};

} // namespace arcane::ui
