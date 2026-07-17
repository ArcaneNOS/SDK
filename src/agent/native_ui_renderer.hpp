#pragma once

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include <arcane/ipc/protocol.hpp>
#include <arcane/ui/wire.hpp>

#include "tnt_native_backend.hpp"

namespace arcane::agent {

class native_ui_renderer final {
public:
    [[nodiscard]] bool apply(
        ipc::feature_id feature,
        const ui::wire::diff_batch& batch) noexcept;
    void retry() noexcept;
    void reset() noexcept;
    [[nodiscard]] bool toggle_window(ipc::feature_id feature) noexcept;
    [[nodiscard]] bool close_window(ipc::feature_id feature) noexcept;
    [[nodiscard]] bool close_topmost_window() noexcept;
    void reconcile_animations() noexcept;
    [[nodiscard]] bool handle_community_reward_message(const MSG& message) noexcept;
    void select_community_tab(std::uint8_t group) noexcept;
    void select_community_row(std::uint8_t row) noexcept;
    void select_specialist_set(
        std::uint8_t set_index,
        std::uint32_t transport_id) noexcept;
    void reconcile_hud_visibility() noexcept;
    void capture_specialist_window(std::uintptr_t window) noexcept;
    void draw_specialist_window(std::uintptr_t window) noexcept;
    void reconcile_specialist_build_selector() noexcept;

private:
    static constexpr std::size_t max_widgets = 128;

    struct view_state final {
        std::array<ui::wire::widget_record, max_widgets> active{};
        std::array<ui::wire::widget_record, max_widgets> staging{};
        std::array<ui::wire::widget_record, max_widgets> rendering{};
        std::array<native_widget_node, max_widgets> native_nodes{};
        std::uintptr_t root_lease = 0;
        std::uint32_t active_generation = 0;
        std::uint32_t staging_generation = 0;
        std::uint32_t total_count = 0;
        std::uint32_t next_index = 0;
        std::uint32_t active_count = 0;
        bool transaction_open = false;
        bool pending_commit = false;
        bool user_visible = false;
        std::uint8_t visible_group = 0;
        std::uint8_t selected_row = 0;
        std::uint64_t activation_order = 0;
    };

    static constexpr std::size_t max_specialist_selectors = 8;

    struct specialist_selector_state final {
        std::array<ui::wire::widget_record, 2> templates{};
        std::array<ui::wire::widget_record, 2> rendering{};
        std::array<native_widget_node, 2> native_nodes{};
        std::uintptr_t root_lease = 0;
        std::uintptr_t window = 0;
        std::uintptr_t vtable = 0;
        std::uintptr_t parent = 0;
        std::uint32_t transport_id = 0;
        std::uint8_t active_set = 1;
        bool second_unlocked = true;
        bool templates_valid = false;
        bool rendering_valid = false;
        std::uint64_t last_draw_tick = 0;
    };

    struct gold_reel_animation_state final {
        static constexpr std::size_t maximum_slots = 10;
        std::array<std::size_t, maximum_slots> node_indices{};
        ui::bounds reel_bounds{};
        std::uint64_t result_signature = 0;
        ULONGLONG started_at = 0;
        ULONGLONG next_claim_attempt = 0;
        UINT_PTR timer = 0;
        std::size_t slot_count = 0;
        std::uint8_t phase = 0;
        std::uint8_t selected_index = 0;
        bool running = false;
        bool claim_sent = false;
    };

    [[nodiscard]] static std::size_t view_index(ipc::feature_id feature) noexcept;
    [[nodiscard]] bool commit(ipc::feature_id feature, view_state& state) noexcept;
    [[nodiscard]] bool commit_records(
        ipc::feature_id feature,
        view_state& state,
        const ui::wire::widget_record* records,
        std::size_t count) noexcept;
    [[nodiscard]] specialist_selector_state* selector_for_window(
        std::uintptr_t window,
        bool allocate) noexcept;
    [[nodiscard]] bool sync_specialist_selector(
        specialist_selector_state& selector,
        bool force) noexcept;
    void park_specialist_selector(specialist_selector_state& selector) noexcept;
    void release_specialist_selector(specialist_selector_state& selector) noexcept;
    [[nodiscard]] bool calculate_hud_layout(
        std::uintptr_t parent,
        std::uintptr_t battle_pass,
        const ui::bounds& battle_pass_bounds,
        ui::bounds& community_bounds,
        ui::bounds& timer_bounds) const noexcept;
    void update_gold_reel_model(
        view_state& state,
        const ui::wire::widget_record* records,
        std::size_t count) noexcept;
    void stop_gold_reel_timer() noexcept;

    std::array<view_state, 9> views_{};
    ULONGLONG next_retry_ms_ = 0;
    std::uint64_t next_activation_order_ = 1;
    std::array<specialist_selector_state, max_specialist_selectors>
        specialist_selectors_{};
    std::uint32_t specialist_model_transport_id_ = 0;
    std::uint8_t specialist_model_active_set_ = 1;
    bool specialist_model_second_unlocked_ = true;
    bool specialist_model_valid_ = false;
    std::int8_t hud_world_state_ = -1;
    ui::bounds hud_community_bounds_{};
    ui::bounds hud_timer_bounds_{};
    bool hud_layout_valid_ = false;
    std::uintptr_t community_reward_pressed_slot_ = 0;
    gold_reel_animation_state gold_reel_{};
};

[[nodiscard]] native_ui_renderer& ui_renderer() noexcept;

} // namespace arcane::agent
