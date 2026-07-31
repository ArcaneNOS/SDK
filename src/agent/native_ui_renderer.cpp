#include "native_ui_renderer.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
#include <limits>
#include <string_view>

#include <arcane/contracts/tnt_native_contract.hpp>

#include "battle_pass_override.hpp"
#include "agent_runtime.hpp"
#include "client_packet_sender.hpp"
#include "native_memory.hpp"
#include "native_state_sampler.hpp"
#include "stock_widget_view.hpp"
#include "tnt_item_slot.hpp"
#include "tnt_native_api.hpp"

namespace arcane::agent {
namespace {

native_ui_renderer global_renderer;

constexpr std::uint32_t bottom_button_owner_global_rva = 0x0051E0C8U;
constexpr std::uint32_t battle_pass_button_offset = 0xC8U;
constexpr std::uint32_t qnaml_prompt_strip_offset = 0xB4U;
constexpr std::uint32_t qnaml_prompt_buttons_offset = 0xC0U;
constexpr std::size_t qnaml_prompt_button_count = 16U;
// The strip keeps the invitation the client will echo back on accept, written by
// the stock show routine alongside the message text. Reading it is how we tell
// which event a prompt belongs to without hooking the packet.
constexpr std::uint32_t qnaml_prompt_callback_offset = 0x8CU;
// Prompt icons come from their own sheet, not the bottom-button sheet the custom
// buttons use, and every slot is a three-state 32x32 tile addressed by a
// descriptor baked into the client - so the icon cannot travel in the packet.
constexpr std::uint32_t qnaml_prompt_icon_sheet = 0x5F000030U;
// Pillar of Hope borrows Instant Combat's prompt so its invitation lands in the
// same slot; the client only dispatches the qnaml types it shipped with, and the
// two events never share an hour. Borrowing the slot means borrowing its tiles,
// so we swap them while a Pillar prompt is up and put the swords back after.
constexpr std::size_t qnaml_prompt_instant_combat_slot = 4U;
constexpr std::uint16_t qnaml_prompt_state_count = 3U;
constexpr std::string_view pillar_of_hope_prompt_guri = "guri^507";
using qnaml_prompt_sprite = std::array<std::uint16_t, 4>;
constexpr std::array<qnaml_prompt_sprite, qnaml_prompt_state_count>
    instant_combat_prompt_sprites{{
        {160U, 90U, 32U, 32U},
        {160U, 122U, 32U, 32U},
        {160U, 154U, 32U, 32U},
    }};
// Free sheet space, written by scripts/modding/patch_pillar_of_hope_prompt_icon.py.
constexpr std::array<qnaml_prompt_sprite, qnaml_prompt_state_count>
    pillar_of_hope_prompt_sprites{{
        {212U, 408U, 32U, 32U},
        {244U, 408U, 32U, 32U},
        {276U, 408U, 32U, 32U},
    }};
// Which button last had an icon applied, and for which invitation. Reconciled
// only from the stock UI thread, like the rest of the HUD state in this file.
std::uintptr_t applied_qnaml_prompt_button = 0;
std::uint32_t applied_qnaml_prompt_digest = 0;
constexpr std::uint32_t minimap_widget_global_rva = 0x0051DF14U;
constexpr std::uint32_t minimap_image_offset = 0xC8U;
constexpr std::uint32_t action_toggle_community_quests = 0xC001U;
constexpr std::uint32_t action_toggle_status_timers = 0xC002U;
constexpr std::uint32_t action_community_task_tab = 0xC011U;
constexpr std::uint32_t action_community_progress_tab = 0xC012U;
constexpr std::uint32_t action_community_first_row = 0xC021U;
constexpr std::uint32_t action_community_last_row = 0xC023U;
constexpr std::uint32_t action_select_specialist_set_1 = 0x0101U;
constexpr std::uint32_t action_select_specialist_set_2 = 0x0102U;
constexpr std::uint32_t action_gold_eater_spin = 0x0201U;
constexpr std::uint32_t action_gold_eater_close = 0x0202U;
constexpr std::uint32_t action_gold_eater_claim = 0x0203U;
constexpr std::uint32_t gold_reel_metadata_mask = 0xFF000000U;
constexpr std::uint32_t gold_reel_metadata_magic = 0x47000000U;
constexpr std::uint32_t gold_reward_label_magic = 0x48000000U;
constexpr std::uint8_t gold_phase_ready = 1U;
constexpr std::uint8_t gold_phase_spinning = 2U;
constexpr std::uint8_t gold_phase_delivered = 3U;
constexpr ULONGLONG gold_reel_duration_ms = 4200U;
constexpr std::int32_t gold_reel_slot_pitch = 62;
constexpr std::size_t gold_reel_rotations = 4U;
constexpr std::string_view community_snapshot_request = "cqopen";
constexpr std::string_view timer_snapshot_request = "arc_timers";
constexpr std::uint8_t community_task_group = 1U;
constexpr std::uint8_t community_progress_group = 2U;
constexpr std::uint8_t community_detail_group_base = 0x11U;
constexpr std::int32_t hud_button_size = 30;
constexpr std::int32_t hud_button_gap = 2;
constexpr std::int32_t specialist_selector_top = 76;
constexpr std::int32_t specialist_selector_gap = 0;
constexpr std::uintptr_t specialist_transport_id_offset = 0x1A0U;
constexpr std::uint64_t specialist_stale_draw_ms = 500U;
constexpr ULONGLONG ui_commit_retry_interval_ms = 100U;

struct gold_reel_descriptor final {
    bool valid = false;
    std::size_t panel_index = 0;
    std::uint8_t phase = 0;
    std::uint8_t selected_index = 0;
    std::uint8_t reward_count = 0;
};

[[nodiscard]] gold_reel_descriptor describe_gold_reel(
    const ui::wire::widget_record* records,
    std::size_t count) noexcept {
    gold_reel_descriptor result{};
    if (records == nullptr) {
        return result;
    }
    for (std::size_t index = 0; index < count; ++index) {
        const ui::wire::widget_record& record = records[index];
        if (record.kind != ui::widget_kind::panel ||
            (record.resource_id & gold_reel_metadata_mask) != gold_reel_metadata_magic) {
            continue;
        }
        result.valid = true;
        result.panel_index = index;
        result.phase = static_cast<std::uint8_t>((record.resource_id >> 16U) & 0xFFU);
        result.selected_index = static_cast<std::uint8_t>(
            (record.resource_id >> 8U) & 0xFFU);
        result.reward_count = static_cast<std::uint8_t>(record.resource_id & 0xFFU);
        if (result.reward_count > 10U ||
            (result.reward_count != 0 && result.selected_index >= result.reward_count)) {
            return {};
        }
        return result;
    }
    return result;
}

void localize_gold_reward_label(
    std::uintptr_t base,
    ui::wire::widget_record* records,
    std::size_t count) noexcept {
    const gold_reel_descriptor reel = describe_gold_reel(records, count);
    if (!reel.valid || reel.phase != gold_phase_delivered ||
        reel.selected_index >= reel.reward_count) {
        return;
    }
    const ui::widget_id reel_id = records[reel.panel_index].id;
    std::uint32_t amount = 0;
    std::size_t reward_index = 0;
    for (std::size_t index = 0; index < count; ++index) {
        const ui::wire::widget_record& record = records[index];
        if (record.kind != ui::widget_kind::icon_slot || record.parent != reel_id) {
            continue;
        }
        if (reward_index++ == reel.selected_index) {
            amount = record.amount;
            break;
        }
    }

    for (std::size_t index = 0; index < count; ++index) {
        ui::wire::widget_record& record = records[index];
        if (record.kind != ui::widget_kind::label ||
            (record.resource_id & gold_reel_metadata_mask) != gold_reward_label_magic) {
            continue;
        }
        const std::uint32_t item_vnum = record.resource_id & 0x0000FFFFU;
        std::array<char, 128> item_name{};
        if (!resolve_tnt_item_name(
                base, item_vnum, item_name.data(), item_name.size())) {
            return;
        }

        record.text.fill('\0');
        constexpr std::string_view prefix = "Reward delivered: ";
        char* cursor = record.text.data();
        char* const end = record.text.data() + record.text.size() - 1U;
        const auto append = [&cursor, end](std::string_view text) noexcept {
            if (text.size() > static_cast<std::size_t>(end - cursor)) {
                return false;
            }
            std::memcpy(cursor, text.data(), text.size());
            cursor += text.size();
            return true;
        };
        if (!append(prefix) || !append(item_name.data()) || !append(" x")) {
            return;
        }
        const auto converted = std::to_chars(cursor, end, amount);
        if (converted.ec != std::errc{}) {
            return;
        }
        *converted.ptr = '\0';
        return;
    }
}

[[nodiscard]] bool same_bounds(
    const ui::bounds& left,
    const ui::bounds& right) noexcept {
    return left.x == right.x && left.y == right.y &&
        left.width == right.width && left.height == right.height;
}

[[nodiscard]] bool read_specialist_transport_id(
    std::uintptr_t window,
    std::uint32_t& transport_id) noexcept {
    transport_id = 0;
    if (!native_memory::has_access(
            window + specialist_transport_id_offset,
            sizeof(transport_id),
            false)) {
        return false;
    }
    __try {
        transport_id = *reinterpret_cast<const std::uint32_t*>(
            window + specialist_transport_id_offset);
        return transport_id != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        transport_id = 0;
        return false;
    }
}

void move_widget_after(
    std::uintptr_t base,
    std::uintptr_t parent,
    std::uintptr_t widget,
    std::uintptr_t anchor) noexcept {
    if (base == 0 || parent == 0 || widget == 0 || anchor == 0 ||
        !stock_widget_view(parent).live(true) ||
        !stock_widget_view(widget).live(true) ||
        !stock_widget_view(anchor).live(true)) {
        return;
    }
    std::uintptr_t widget_parent = 0;
    std::uintptr_t anchor_parent = 0;
    if (!stock_widget_view(widget).parent(widget_parent) || widget_parent != parent ||
        !stock_widget_view(anchor).parent(anchor_parent) || anchor_parent != parent) {
        return;
    }

    std::uintptr_t child_list = 0;
    __try {
        child_list = *reinterpret_cast<const std::uintptr_t*>(
            parent + contracts::tnt::widget_child_list_offset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    if (child_list == 0 || !native_memory::has_access(child_list, 0x10U, true)) {
        return;
    }

    const std::uintptr_t index_of_fn =
        base + contracts::tnt::child_list_index_of_rva;
    const std::uintptr_t move_fn = base + contracts::tnt::child_list_move_rva;
    std::int32_t widget_index = -1;
    std::int32_t anchor_index = -1;
    __try {
        __asm {
            mov edx, widget
            mov eax, child_list
            call index_of_fn
            mov widget_index, eax
        }
        __asm {
            mov edx, anchor
            mov eax, child_list
            call index_of_fn
            mov anchor_index, eax
        }
        if (widget_index < 0 || anchor_index < 0) {
            return;
        }
        if (widget_index < anchor_index) {
            --anchor_index;
        }
        const std::int32_t target_index = anchor_index + 1;
        if (widget_index == target_index) {
            return;
        }
        __asm {
            mov ecx, target_index
            mov edx, widget_index
            mov eax, child_list
            call move_fn
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void move_widget_to_end(
    std::uintptr_t base,
    std::uintptr_t parent,
    std::uintptr_t widget) noexcept {
    if (widget == 0) {
        return;
    }
    std::array<std::uintptr_t, 1024> children{};
    std::size_t count = 0;
    if (!stock_widget_view(parent).children(children, count) || count < 2U) {
        return;
    }
    for (std::size_t index = count; index != 0; --index) {
        const std::uintptr_t anchor = children[index - 1U];
        if (anchor != 0 && anchor != widget) {
            move_widget_after(base, parent, widget, anchor);
            return;
        }
    }
}

[[nodiscard]] bool absolute_widget_border(
    std::uintptr_t widget,
    stock_widget_border& output) noexcept {
    output = {};
    stock_widget_border local{};
    if (!stock_widget_view(widget).border(local)) {
        return false;
    }
    std::int32_t left = local.left;
    std::int32_t top = local.top;
    std::uintptr_t current = widget;
    for (std::size_t depth = 0; depth < 16U; ++depth) {
        std::uintptr_t parent = 0;
        if (!stock_widget_view(current).parent(parent)) {
            return false;
        }
        if (parent == 0) {
            const std::int32_t right = left + local.width();
            const std::int32_t bottom = top + local.height();
            if (left < std::numeric_limits<std::int16_t>::min() ||
                top < std::numeric_limits<std::int16_t>::min() ||
                right > std::numeric_limits<std::int16_t>::max() ||
                bottom > std::numeric_limits<std::int16_t>::max()) {
                return false;
            }
            output = {
                static_cast<std::int16_t>(left),
                static_cast<std::int16_t>(top),
                static_cast<std::int16_t>(right),
                static_cast<std::int16_t>(bottom)};
            return true;
        }
        stock_widget_border parent_border{};
        if (!stock_widget_view(parent).border(parent_border)) {
            return false;
        }
        left += parent_border.left;
        top += parent_border.top;
        current = parent;
    }
    return false;
}

[[nodiscard]] bool widget_effectively_visible(std::uintptr_t widget) noexcept {
    std::uintptr_t current = widget;
    for (std::size_t depth = 0; depth < 16U && current != 0; ++depth) {
        bool visible = false;
        std::uintptr_t parent = 0;
        if (!stock_widget_view(current).visible(visible) || !visible ||
            !stock_widget_view(current).parent(parent)) {
            return false;
        }
        current = parent;
    }
    return current == 0;
}

// Identifies the pending invitation, and says whether it is the Pillar of Hope
// one. The callback is a Delphi string whose spaces the server escaped to '^',
// so it reads "#guri^507". The digest travels with the answer because the icon
// has to be reapplied when the invitation changes, not when the event does -
// two Pillar prompts in a row still each need their own pass.
struct qnaml_prompt_identity final {
    bool resolved = false;
    bool pillar = false;
    std::uint32_t digest = 0;
};

[[nodiscard]] qnaml_prompt_identity qnaml_prompt_invitation(
    std::uintptr_t prompt_strip) noexcept {
    qnaml_prompt_identity identity{};
    std::uintptr_t callback = 0;
    if (!native_memory::read_pointer(prompt_strip + qnaml_prompt_callback_offset, callback) ||
        callback == 0) {
        return identity;
    }

    std::array<char, 64> text{};
    std::size_t length = 0;
    __try {
        const std::int32_t signed_length =
            *(reinterpret_cast<const std::int32_t*>(callback) - 1);
        if (signed_length <= 0 ||
            static_cast<std::size_t>(signed_length) >= text.size()) {
            return identity;
        }
        length = static_cast<std::size_t>(signed_length);
        std::memcpy(text.data(), reinterpret_cast<const char*>(callback), length);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return identity;
    }

    const std::string_view callback_text(text.data(), length);
    identity.resolved = true;
    identity.pillar = callback_text.find(pillar_of_hope_prompt_guri) != std::string_view::npos;
    identity.digest = 2166136261U;
    for (const char character : callback_text) {
        identity.digest = (identity.digest ^ static_cast<std::uint8_t>(character)) * 16777619U;
    }
    return identity;
}

// Point the borrowed slot at the totem or back at the stock crossed swords, the
// same way the client configures it at 0x5EE625.
//
// Applied once per invitation rather than on every pass. SetStateCount is not the
// plain setter its name suggests: it forwards to the panel's mode setter, which
// reallocates the widget's state array through the client's memory manager. The
// client does that once, when it builds the widget; repeating it ten times a
// second for as long as a prompt is on screen churns a live widget's storage
// under the renderer for no gain.
void retarget_qnaml_prompt_icon(
    std::uintptr_t base,
    std::uintptr_t prompt_strip,
    std::uintptr_t prompt_button) noexcept {
    const qnaml_prompt_identity identity = qnaml_prompt_invitation(prompt_strip);
    if (!identity.resolved) {
        // The strip is mid-rebuild or carries no callback. Leaving the icon as it
        // stands beats falling back to the swords and flipping again next pass,
        // which is the flicker this slot already had once.
        return;
    }
    if (applied_qnaml_prompt_button == prompt_button &&
        applied_qnaml_prompt_digest == identity.digest) {
        return;
    }
    applied_qnaml_prompt_button = prompt_button;
    applied_qnaml_prompt_digest = identity.digest;

    const bool pillar = identity.pillar;
    const std::uintptr_t set_state_count =
        base + contracts::tnt::graphic_button_set_state_count_rva;
    const std::uintptr_t set_state_image = base + contracts::tnt::panel_set_image_rva;
    constexpr std::uint16_t state_count = qnaml_prompt_state_count;

    __try {
        *reinterpret_cast<std::uint32_t*>(prompt_button + 0x51U) = qnaml_prompt_icon_sheet;
        __asm {
            mov dx, state_count
            mov eax, prompt_button
            call set_state_count
        }
        for (std::uint16_t index = 0; index < state_count; ++index) {
            const std::uintptr_t descriptor = reinterpret_cast<std::uintptr_t>(
                pillar ? pillar_of_hope_prompt_sprites[index].data()
                       : instant_combat_prompt_sprites[index].data());
            __asm {
                mov ecx, descriptor
                mov dx, index
                mov eax, prompt_button
                call set_state_image
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void position_qnaml_prompt_strip(
    std::uintptr_t base,
    std::uintptr_t hud_parent,
    const ui::bounds& timer_bounds) noexcept {
    std::uintptr_t owner = 0;
    std::uintptr_t prompt_strip = 0;
    std::uintptr_t prompt_parent = 0;
    stock_widget_border strip_border{};
    if (base == 0 || hud_parent == 0 ||
        !native_memory::read_pointer(base + bottom_button_owner_global_rva, owner) ||
        !native_memory::read_pointer(owner + qnaml_prompt_strip_offset, prompt_strip) ||
        !stock_widget_view(prompt_strip).parent(prompt_parent) ||
        prompt_parent != hud_parent ||
        !stock_widget_view(prompt_strip).border(strip_border)) {
        return;
    }

    // Settle the invitation's icon first, addressing its slot directly, because the
    // positioning loop below stops at the first visible button. Slots 0-3 are the
    // event-time, parcel, note and message notifications, so any one of those showing took
    // that early return and left the invitation on the stock crossed swords - then the
    // totem came back once it cleared. That alternation is what looked like the two
    // events' icons swapping.
    std::uintptr_t invitation_button = 0;
    bool invitation_visible = false;
    if (native_memory::read_pointer(
            prompt_strip + qnaml_prompt_buttons_offset +
                qnaml_prompt_instant_combat_slot * sizeof(std::uintptr_t),
            invitation_button) &&
        stock_widget_view(invitation_button).visible(invitation_visible) && invitation_visible) {
        retarget_qnaml_prompt_icon(base, prompt_strip, invitation_button);
    } else {
        // Forget what was applied while the slot is down, so the next prompt
        // settles its own icon even if the client rebuilt the widget meanwhile.
        applied_qnaml_prompt_button = 0;
        applied_qnaml_prompt_digest = 0;
    }

    for (std::size_t index = 0; index < qnaml_prompt_button_count; ++index) {
        std::uintptr_t prompt_button = 0;
        bool visible = false;
        stock_widget_border button_border{};
        if (!native_memory::read_pointer(
                prompt_strip + qnaml_prompt_buttons_offset +
                    index * sizeof(std::uintptr_t),
                prompt_button) ||
            !stock_widget_view(prompt_button).visible(visible) || !visible ||
            !stock_widget_view(prompt_button).border(button_border)) {
            continue;
        }
        const std::int32_t desired_left = timer_bounds.x - button_border.left;
        const std::int32_t desired_top = timer_bounds.y - button_border.height() -
            hud_button_gap - button_border.top;
        const stock_widget_border desired{
            static_cast<std::int16_t>(desired_left),
            static_cast<std::int16_t>(desired_top),
            static_cast<std::int16_t>(desired_left + strip_border.width()),
            static_cast<std::int16_t>(desired_top + strip_border.height())};
        (void)stock_widget_view(prompt_strip).set_border(desired);
        return;
    }
}

[[nodiscard]] bool bottom_button_anchor(
    std::uintptr_t base,
    std::uintptr_t& parent,
    std::uintptr_t& battle_pass,
    stock_widget_border& parent_border,
    stock_widget_border& battle_pass_border) noexcept {
    std::uintptr_t owner = 0;
    return native_memory::read_pointer(base + bottom_button_owner_global_rva, owner) &&
        owner != 0 &&
        native_memory::read_pointer(owner + battle_pass_button_offset, battle_pass) &&
        battle_pass != 0 && stock_widget_view(battle_pass).parent(parent) && parent != 0 &&
        stock_widget_view(parent).border(parent_border) &&
        stock_widget_view(battle_pass).border(battle_pass_border);
}

[[nodiscard]] bool minimap_anchor(
    std::uintptr_t base,
    std::uintptr_t& parent,
    stock_widget_border& minimap_border,
    stock_widget_border& image_border) noexcept {
    std::uintptr_t minimap = 0;
    std::uintptr_t image = 0;
    return native_memory::read_pointer(base + minimap_widget_global_rva, minimap) &&
        minimap != 0 && stock_widget_view(minimap).parent(parent) && parent != 0 &&
        stock_widget_view(minimap).border(minimap_border) &&
        native_memory::read_pointer(minimap + minimap_image_offset, image) && image != 0 &&
        stock_widget_view(image).border(image_border);
}

void handle_embedded_action(std::uint32_t action, std::uint32_t) noexcept {
    if (action == action_toggle_community_quests) {
        if (ui_renderer().toggle_window(ipc::feature_id::community_quests)) {
            (void)send_client_packet(
                community_snapshot_request.data(), community_snapshot_request.size());
        }
    } else if (action == action_toggle_status_timers) {
        if (ui_renderer().toggle_window(ipc::feature_id::status_timers)) {
            (void)send_client_packet(
                timer_snapshot_request.data(), timer_snapshot_request.size());
        }
    } else if (action == action_community_task_tab) {
        ui_renderer().select_community_tab(community_task_group);
    } else if (action == action_community_progress_tab) {
        ui_renderer().select_community_tab(community_progress_group);
    } else if (action >= action_community_first_row &&
               action <= action_community_last_row) {
        ui_renderer().select_community_row(static_cast<std::uint8_t>(
            action - action_community_first_row));
    } else if (action == action_gold_eater_close) {
        (void)ui_renderer().close_window(ipc::feature_id::gold_eater);
    } else if (action == action_gold_eater_spin) {
        // This callback already runs on the game's UI thread, which is the
        // only safe place to call the stock PacketSend routine.  Sending the
        // request directly also avoids making a user click depend on the
        // agent -> host -> agent command round-trip.  The authoritative
        // `geres` packet still flows through the host and supplies the actual
        // reward items rendered by the reel.
        constexpr std::string_view spin_packet = "gespin";
        (void)send_client_packet(spin_packet.data(), spin_packet.size());
    }
}

void handle_specialist_action(
    std::uint32_t action,
    std::uint32_t transport_id) noexcept {
    if (action != action_select_specialist_set_1 &&
        action != action_select_specialist_set_2) {
        return;
    }
    if (runtime().emit_native_action(
            ipc::feature_id::specialist_build_sets, action, transport_id)) {
        ui_renderer().select_specialist_set(
            action == action_select_specialist_set_2 ? 2U : 1U,
            transport_id);
    }
}

} // namespace

native_ui_renderer& ui_renderer() noexcept {
    return global_renderer;
}

std::size_t native_ui_renderer::view_index(ipc::feature_id feature) noexcept {
    switch (feature) {
        case ipc::feature_id::community_quests: return 0;
        case ipc::feature_id::status_timers: return 1;
        case ipc::feature_id::specialist_build_sets: return 2;
        case ipc::feature_id::gold_eater: return 3;
        case ipc::feature_id::map_boss: return 4;
        case ipc::feature_id::raid_box_drop: return 5;
        case ipc::feature_id::ftpt_gauge: return 6;
        case ipc::feature_id::battle_pass: return 7;
        case ipc::feature_id::raid_list: return 8;
        default: return std::numeric_limits<std::size_t>::max();
    }
}

bool native_ui_renderer::apply(
    ipc::feature_id feature,
    const ui::wire::diff_batch& batch) noexcept {
    const std::size_t index = view_index(feature);
    if (index >= views_.size()) {
        return false;
    }
    view_state& state = views_[index];
    if (feature == ipc::feature_id::community_quests && state.visible_group == 0) {
        state.visible_group = community_task_group;
    }
    const ui::wire::batch_header& header = batch.header;
    if (header.total_count > max_widgets || header.record_count > ui::wire::records_per_batch) {
        return false;
    }

    if ((header.flags & ui::wire::batch_begin) != 0) {
        state.staging_generation = header.generation;
        state.total_count = header.total_count;
        state.next_index = 0;
        state.transaction_open = true;
    }
    if (!state.transaction_open || state.staging_generation != header.generation ||
        state.total_count != header.total_count || state.next_index != header.first_index ||
        header.record_count > state.total_count - state.next_index) {
        state.transaction_open = false;
        return false;
    }

    if (header.record_count != 0) {
        std::memcpy(
            state.staging.data() + state.next_index,
            batch.records.data(),
            static_cast<std::size_t>(header.record_count) * sizeof(ui::wire::widget_record));
    }
    state.next_index += header.record_count;
    if ((header.flags & ui::wire::batch_end) == 0) {
        return true;
    }
    if (state.next_index != state.total_count) {
        state.transaction_open = false;
        return false;
    }

    state.transaction_open = false;
    if (feature == ipc::feature_id::gold_eater) {
        const gold_reel_descriptor reel = describe_gold_reel(
            state.staging.data(), state.total_count);
        const bool should_open = reel.valid &&
            (reel.phase == gold_phase_ready ||
             (state.active_count == 0 && reel.phase == gold_phase_spinning));
        if (should_open) {
            if (!state.user_visible) {
                state.activation_order = next_activation_order_++;
                if (next_activation_order_ == 0) {
                    next_activation_order_ = 1;
                }
            }
            state.user_visible = true;
        }
    }
    state.pending_commit = true;
    if (feature == ipc::feature_id::battle_pass) {
        publish_battle_pass_overrides(state.staging.data(), state.total_count);
    }
    if (commit(feature, state)) {
        std::copy_n(state.staging.begin(), state.total_count, state.active.begin());
        state.active_count = state.total_count;
        state.active_generation = state.staging_generation;
        state.pending_commit = false;
    } else {
        next_retry_ms_ = ::GetTickCount64() + ui_commit_retry_interval_ms;
    }
    return true;
}

bool native_ui_renderer::commit(ipc::feature_id feature, view_state& state) noexcept {
    return commit_records(
        feature, state, state.staging.data(), state.total_count);
}

bool native_ui_renderer::calculate_hud_layout(
    std::uintptr_t parent,
    std::uintptr_t battle_pass,
    const ui::bounds& battle_pass_bounds,
    ui::bounds& community_bounds,
    ui::bounds& timer_bounds) const noexcept {
    if (parent == 0 || battle_pass == 0 || battle_pass_bounds.width <= 0 ||
        battle_pass_bounds.height <= 0) {
        return false;
    }

    const ui::bounds right_top{
        battle_pass_bounds.x + battle_pass_bounds.width + hud_button_gap,
        battle_pass_bounds.y,
        hud_button_size,
        hud_button_size};
    community_bounds = right_top;
    timer_bounds = {
        battle_pass_bounds.x - hud_button_size - hud_button_gap,
        battle_pass_bounds.y + battle_pass_bounds.height + hud_button_gap,
        hud_button_size,
        hud_button_size};
    return true;
}

bool native_ui_renderer::commit_records(
    ipc::feature_id feature,
    view_state& state,
    const ui::wire::widget_record* records,
    std::size_t count) noexcept {
    if (records == nullptr || count > state.rendering.size()) {
        return false;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return false;
    }

    if (feature == ipc::feature_id::community_quests ||
        feature == ipc::feature_id::status_timers) {
        std::uintptr_t parent = 0;
        std::uintptr_t battle_pass = 0;
        stock_widget_border parent_border{};
        stock_widget_border battle_pass_border{};
        if (!bottom_button_anchor(
                base, parent, battle_pass, parent_border, battle_pass_border)) {
            return false;
        }
        bool battle_pass_visible = false;
        const bool in_world = current_player_character_id() > 0 &&
            stock_widget_view(battle_pass).visible(battle_pass_visible) &&
            battle_pass_visible;
        hud_world_state_ = in_world ? 1 : 0;
        const ui::bounds battle_pass_bounds{
            battle_pass_border.left,
            battle_pass_border.top,
            battle_pass_border.width(),
            battle_pass_border.height()};
        ui::bounds community_bounds{};
        ui::bounds timer_bounds{};
        if (!calculate_hud_layout(
                parent,
                battle_pass,
                battle_pass_bounds,
                community_bounds,
                timer_bounds)) {
            return false;
        }
        hud_community_bounds_ = community_bounds;
        hud_timer_bounds_ = timer_bounds;
        hud_layout_valid_ = true;
        std::copy_n(records, count, state.rendering.begin());

        if (feature == ipc::feature_id::community_quests) {
            std::size_t selectable_rows = 0;
            for (std::size_t index = 0; index < count; ++index) {
                const std::uint32_t action = state.rendering[index].action;
                if (action >= action_community_first_row &&
                    action <= action_community_last_row) {
                    selectable_rows = std::max<std::size_t>(
                        selectable_rows,
                        action - action_community_first_row + 1U);
                }
            }
            if (selectable_rows == 0 || state.selected_row >= selectable_rows) {
                state.selected_row = 0;
            }
        }

        bool button_found = false;
        for (std::size_t index = 0; index < count; ++index) {
            ui::wire::widget_record& record = state.rendering[index];
            const bool feature_button = record.kind == ui::widget_kind::icon_button &&
                (record.action == action_toggle_community_quests ||
                 record.action == action_toggle_status_timers);
            if (!feature_button) {
                bool group_visible = record.reserved == 0 ||
                    record.reserved == state.visible_group;
                if (feature == ipc::feature_id::community_quests &&
                    record.reserved >= community_detail_group_base &&
                    record.reserved < community_detail_group_base + 3U) {
                    group_visible = state.visible_group == community_task_group &&
                        record.reserved == community_detail_group_base + state.selected_row;
                }
                if (feature == ipc::feature_id::community_quests &&
                    record.kind == ui::widget_kind::text_button) {
                    if (record.action == action_community_task_tab) {
                        record.visual_style = static_cast<std::uint32_t>(
                            state.visible_group == community_task_group
                                ? ui::button_skin::tab_active
                                : ui::button_skin::tab_inactive);
                    } else if (record.action == action_community_progress_tab) {
                        record.visual_style = static_cast<std::uint32_t>(
                            state.visible_group == community_progress_group
                                ? ui::button_skin::tab_active
                                : ui::button_skin::tab_inactive);
                    } else if (record.action >= action_community_first_row &&
                               record.action <= action_community_last_row) {
                        const std::uint8_t row = static_cast<std::uint8_t>(
                            record.action - action_community_first_row);
                        record.visual_style = static_cast<std::uint32_t>(
                            row == state.selected_row
                                ? ui::button_skin::navigation_active
                                : ui::button_skin::navigation_inactive);
                    }
                }
                if (in_world && state.user_visible && group_visible) {
                    record.flags |= ui::wire::widget_visible;
                } else {
                    record.flags &= ~ui::wire::widget_visible;
                }
                continue;
            }

            button_found = true;
            if (in_world) {
                record.flags |= ui::wire::widget_visible | ui::wire::widget_enabled;
            } else {
                record.flags &= ~(ui::wire::widget_visible | ui::wire::widget_enabled);
            }
            record.rectangle = feature == ipc::feature_id::community_quests
                ? community_bounds
                : timer_bounds;
        }
        return button_found && commit_tnt_tree_under(
            feature,
            parent,
            state.rendering.data(),
            count,
            state.native_nodes.data(),
            state.native_nodes.size(),
            state.root_lease,
            handle_embedded_action);
    }

    if (feature == ipc::feature_id::gold_eater) {
        std::copy_n(records, count, state.rendering.begin());
        localize_gold_reward_label(base, state.rendering.data(), count);
        if (!state.user_visible) {
            for (std::size_t index = 0; index < count; ++index) {
                state.rendering[index].flags &= ~ui::wire::widget_visible;
            }
        }
        const bool committed = commit_tnt_tree(
            feature,
            state.rendering.data(),
            count,
            state.native_nodes.data(),
            state.native_nodes.size(),
            state.root_lease,
            handle_embedded_action);
        if (committed) {
            update_gold_reel_model(state, state.rendering.data(), count);
        }
        return committed;
    }

    if (feature == ipc::feature_id::specialist_build_sets) {
        if (count != 2) {
            return false;
        }
        release_tnt_tree(
            state.native_nodes.data(), state.native_nodes.size(), state.root_lease);
        specialist_model_transport_id_ = records[0].action_argument != 0
            ? records[0].action_argument
            : records[1].action_argument;
        specialist_model_active_set_ =
            records[1].visual_style == static_cast<std::uint32_t>(
                ui::button_skin::specialist_active)
            ? 2U
            : 1U;
        specialist_model_second_unlocked_ =
            (records[1].flags & ui::wire::widget_enabled) != 0;
        specialist_model_valid_ = true;

        for (specialist_selector_state& selector : specialist_selectors_) {
            if (selector.window == 0) {
                continue;
            }
            std::copy_n(records, 2, selector.templates.begin());
            selector.templates_valid = true;
            if (specialist_model_transport_id_ == 0 ||
                selector.transport_id == specialist_model_transport_id_) {
                selector.active_set = specialist_model_active_set_;
                selector.second_unlocked = specialist_model_second_unlocked_;
            }
            (void)sync_specialist_selector(selector, true);
        }
        return true;
    }

    if (feature == ipc::feature_id::map_boss) {
        std::uintptr_t parent = 0;
        stock_widget_border minimap_border{};
        stock_widget_border image_border{};
        if (count < 2 || !minimap_anchor(
                base, parent, minimap_border, image_border)) {
            return false;
        }
        std::copy_n(records, count, state.rendering.begin());
        const std::int32_t right = minimap_border.left + image_border.left - 12;
        const std::int32_t left = std::max(4, right - 260);
        const std::int32_t top = minimap_border.top + image_border.top + 24;
        state.rendering[0].rectangle = {left, top, 260, 32};
        state.rendering[1].rectangle = {7, 5, 246, 20};
        return commit_tnt_tree_under(
            feature,
            parent,
            state.rendering.data(),
            count,
            state.native_nodes.data(),
            state.native_nodes.size(),
            state.root_lease);
    }

    if (feature == ipc::feature_id::battle_pass) {
        // Battle-pass descriptions belong to the stock mission rows. The host
        // tree is a bounded transport catalog, not a second on-screen window.
        release_tnt_tree(
            state.native_nodes.data(), state.native_nodes.size(), state.root_lease);
        return true;
    }

    if (feature == ipc::feature_id::ftpt_gauge ||
        feature == ipc::feature_id::raid_list) {
        // Arcane already renders both packet families in stock UI. Their host
        // trees are state mirrors only; rendering them here duplicates the
        // stock FTPT gauge and opens an unsolicited raid-list window whenever
        // a server refresh arrives.
        release_tnt_tree(
            state.native_nodes.data(), state.native_nodes.size(), state.root_lease);
        return true;
    }

    return commit_tnt_tree(
        feature,
        records,
        count,
        state.native_nodes.data(),
        state.native_nodes.size(),
        state.root_lease);
}

void native_ui_renderer::retry() noexcept {
    constexpr std::array<ipc::feature_id, 9> features{{
        ipc::feature_id::community_quests,
        ipc::feature_id::status_timers,
        ipc::feature_id::specialist_build_sets,
        ipc::feature_id::gold_eater,
        ipc::feature_id::map_boss,
        ipc::feature_id::raid_box_drop,
        ipc::feature_id::ftpt_gauge,
        ipc::feature_id::battle_pass,
        ipc::feature_id::raid_list,
    }};
    const bool has_pending_commit = std::any_of(
        views_.begin(),
        views_.end(),
        [](const view_state& state) noexcept {
            return state.pending_commit;
        });
    if (!has_pending_commit) {
        return;
    }

    const ULONGLONG now = ::GetTickCount64();
    if (now < next_retry_ms_) {
        return;
    }
    next_retry_ms_ = now + ui_commit_retry_interval_ms;

    for (std::size_t index = 0; index < views_.size(); ++index) {
        view_state& state = views_[index];
        if (!state.pending_commit || !commit(features[index], state)) {
            continue;
        }
        std::copy_n(state.staging.begin(), state.total_count, state.active.begin());
        state.active_count = state.total_count;
        state.active_generation = state.staging_generation;
        state.pending_commit = false;
    }
}

void native_ui_renderer::stop_gold_reel_timer() noexcept {
    if (gold_reel_.timer != 0) {
        (void)::KillTimer(nullptr, gold_reel_.timer);
        gold_reel_.timer = 0;
    }
}

void native_ui_renderer::update_gold_reel_model(
    view_state& state,
    const ui::wire::widget_record* records,
    std::size_t count) noexcept {
    const gold_reel_descriptor reel = describe_gold_reel(records, count);
    if (!reel.valid) {
        stop_gold_reel_timer();
        gold_reel_ = {};
        return;
    }

    std::array<std::size_t, gold_reel_animation_state::maximum_slots> node_indices{};
    std::size_t slot_count = 0;
    const ui::widget_id reel_id = records[reel.panel_index].id;
    std::uint64_t signature = 1469598103934665603ULL;
    const auto mix = [&signature](const void* data, std::size_t size) noexcept {
        const auto* bytes = static_cast<const std::uint8_t*>(data);
        for (std::size_t index = 0; index < size; ++index) {
            signature ^= bytes[index];
            signature *= 1099511628211ULL;
        }
    };
    mix(&reel.phase, sizeof(reel.phase));
    mix(&reel.selected_index, sizeof(reel.selected_index));
    mix(&reel.reward_count, sizeof(reel.reward_count));
    for (std::size_t index = 0; index < count; ++index) {
        const ui::wire::widget_record& record = records[index];
        if (record.kind != ui::widget_kind::icon_slot || record.parent != reel_id) {
            continue;
        }
        if (slot_count >= node_indices.size()) {
            stop_gold_reel_timer();
            gold_reel_ = {};
            return;
        }
        node_indices[slot_count++] = index;
        mix(&record.resource_id, sizeof(record.resource_id));
        mix(&record.amount, sizeof(record.amount));
    }
    if (slot_count != reel.reward_count) {
        stop_gold_reel_timer();
        gold_reel_ = {};
        return;
    }

    if (reel.phase == gold_phase_ready) {
        stop_gold_reel_timer();
        gold_reel_ = {};
        gold_reel_.phase = gold_phase_ready;
        return;
    }

    const bool new_result = reel.phase == gold_phase_spinning &&
        (gold_reel_.result_signature != signature ||
         gold_reel_.phase != gold_phase_spinning);
    if (new_result) {
        stop_gold_reel_timer();
        gold_reel_ = {};
        gold_reel_.result_signature = signature;
        gold_reel_.started_at = ::GetTickCount64();
        gold_reel_.running = true;
        gold_reel_.timer = ::SetTimer(nullptr, 0, 16U, nullptr);
    } else if (reel.phase != gold_phase_spinning) {
        stop_gold_reel_timer();
        gold_reel_.running = false;
        gold_reel_.claim_sent = reel.phase == gold_phase_delivered;
    }

    gold_reel_.node_indices = node_indices;
    gold_reel_.slot_count = slot_count;
    gold_reel_.reel_bounds = records[reel.panel_index].rectangle;
    gold_reel_.phase = reel.phase;
    gold_reel_.selected_index = reel.selected_index;
    (void)state;
}

void native_ui_renderer::reconcile_animations() noexcept {
    if (gold_reel_.phase != gold_phase_spinning || gold_reel_.slot_count == 0) {
        return;
    }
    view_state& state = views_[view_index(ipc::feature_id::gold_eater)];
    if (state.active_count == 0) {
        return;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return;
    }

    const ULONGLONG now = ::GetTickCount64();
    if (gold_reel_.running) {
        const ULONGLONG elapsed = now - gold_reel_.started_at;
        const double progress = std::min(
            1.0,
            static_cast<double>(elapsed) / static_cast<double>(gold_reel_duration_ms));
        const double remaining = 1.0 - progress;
        const double eased = 1.0 - remaining * remaining * remaining * remaining * remaining;
        const double span = static_cast<double>(gold_reel_.slot_count) *
            static_cast<double>(gold_reel_slot_pitch);
        const double travel = static_cast<double>(
            gold_reel_rotations * gold_reel_.slot_count + gold_reel_.selected_index) *
            static_cast<double>(gold_reel_slot_pitch) * eased;

        for (std::size_t slot = 0; slot < gold_reel_.slot_count; ++slot) {
            const std::size_t node_index = gold_reel_.node_indices[slot];
            if (node_index >= state.active_count ||
                node_index >= state.native_nodes.size()) {
                continue;
            }
            native_widget_node& node = state.native_nodes[node_index];
            const ui::wire::widget_record& record = state.active[node_index];
            // The reel animates between commits, so its nodes are the ones most
            // likely to outlive the widgets they name.
            if (record.kind != ui::widget_kind::icon_slot || !node_still_live(node)) {
                continue;
            }
            double offset = static_cast<double>(slot * gold_reel_slot_pitch) - travel;
            offset -= std::floor((offset + span / 2.0) / span) * span;
            const std::int32_t left =
                (gold_reel_.reel_bounds.width - record.rectangle.width) / 2 +
                static_cast<std::int32_t>(std::lround(offset));
            const ui::bounds bounds{
                left,
                record.rectangle.y,
                record.rectangle.width,
                record.rectangle.height};
            (void)tnt_native::set_bounds(base, node.object, bounds);
            const bool inside = left >= 0 &&
                left + record.rectangle.width <= gold_reel_.reel_bounds.width;
            (void)stock_widget_view(node.object).set_visible(inside);
        }
        if (progress >= 1.0) {
            gold_reel_.running = false;
            gold_reel_.next_claim_attempt = now;
        }
    }

    if (!gold_reel_.running && !gold_reel_.claim_sent &&
        now >= gold_reel_.next_claim_attempt) {
        gold_reel_.claim_sent = runtime().emit_native_action(
            ipc::feature_id::gold_eater, action_gold_eater_claim, 0);
        gold_reel_.next_claim_attempt = now + 250U;
        if (gold_reel_.claim_sent) {
            stop_gold_reel_timer();
        }
    }
}

void native_ui_renderer::reset() noexcept {
    stop_gold_reel_timer();
    gold_reel_ = {};
    for (view_state& state : views_) {
        release_tnt_tree(
            state.native_nodes.data(), state.native_nodes.size(), state.root_lease);
        state = {};
    }
    for (specialist_selector_state& selector : specialist_selectors_) {
        release_specialist_selector(selector);
    }
    next_retry_ms_ = 0;
    applied_qnaml_prompt_button = 0;
    applied_qnaml_prompt_digest = 0;
    next_activation_order_ = 1;
    specialist_model_transport_id_ = 0;
    specialist_model_active_set_ = 1;
    specialist_model_second_unlocked_ = true;
    specialist_model_valid_ = false;
    hud_world_state_ = -1;
    hud_community_bounds_ = {};
    hud_timer_bounds_ = {};
    hud_layout_valid_ = false;
    community_reward_pressed_slot_ = 0;
    reset_battle_pass_overrides();
}

bool native_ui_renderer::toggle_window(ipc::feature_id feature) noexcept {
    if (feature != ipc::feature_id::community_quests &&
        feature != ipc::feature_id::status_timers) {
        return false;
    }
    if (current_player_character_id() <= 0) {
        return false;
    }
    const std::size_t index = view_index(feature);
    if (index >= views_.size()) {
        return false;
    }
    view_state& state = views_[index];
    if (state.active_count == 0) {
        return state.user_visible;
    }
    const bool previous = state.user_visible;
    state.user_visible = !state.user_visible;
    if (feature == ipc::feature_id::community_quests && !state.user_visible) {
        community_reward_pressed_slot_ = 0;
    }
    if (state.user_visible) {
        state.activation_order = next_activation_order_++;
        if (next_activation_order_ == 0) {
            next_activation_order_ = 1;
        }
    }
    if (!commit_records(
            feature, state, state.active.data(), state.active_count)) {
        state.user_visible = previous;
        return previous;
    }
    return state.user_visible;
}

bool native_ui_renderer::close_window(ipc::feature_id feature) noexcept {
    if (feature != ipc::feature_id::community_quests &&
        feature != ipc::feature_id::status_timers &&
        feature != ipc::feature_id::gold_eater) {
        return false;
    }
    const std::size_t index = view_index(feature);
    if (index >= views_.size()) {
        return false;
    }
    view_state& state = views_[index];
    if (!state.user_visible || state.active_count == 0) {
        return false;
    }
    state.user_visible = false;
    if (feature == ipc::feature_id::community_quests) {
        community_reward_pressed_slot_ = 0;
    }
    if (!commit_records(feature, state, state.active.data(), state.active_count)) {
        state.user_visible = true;
        return false;
    }
    return true;
}

bool native_ui_renderer::close_topmost_window() noexcept {
    std::size_t selected = views_.size();
    std::uint64_t newest = 0;
    constexpr std::array<std::size_t, 3> closable{{0U, 1U, 3U}};
    for (const std::size_t index : closable) {
        if (views_[index].user_visible && views_[index].activation_order >= newest) {
            selected = index;
            newest = views_[index].activation_order;
        }
    }
    if (selected != 3U && views_[0].user_visible && views_[1].user_visible &&
        views_[0].root_lease != 0 && views_[0].root_lease == views_[1].root_lease) {
        std::array<std::uintptr_t, 1024> children{};
        std::size_t child_count = 0;
        if (stock_widget_view(views_[0].root_lease).children(children, child_count)) {
            std::size_t first_position = 0;
            std::size_t second_position = 0;
            bool first_found = false;
            bool second_found = false;
            const std::uintptr_t first_window = views_[0].native_nodes[0].object;
            const std::uintptr_t second_window = views_[1].native_nodes[0].object;
            for (std::size_t index = 0; index < child_count; ++index) {
                if (children[index] == first_window) {
                    first_position = index;
                    first_found = true;
                }
                if (children[index] == second_window) {
                    second_position = index;
                    second_found = true;
                }
            }
            if (first_found && second_found) {
                selected = first_position > second_position ? 0U : 1U;
            }
        }
    }
    if (selected != 0U && selected != 1U && selected != 3U) {
        return false;
    }
    const ipc::feature_id feature = selected == 0U
        ? ipc::feature_id::community_quests
        : (selected == 1U
            ? ipc::feature_id::status_timers
            : ipc::feature_id::gold_eater);
    return close_window(feature);
}

bool native_ui_renderer::handle_community_reward_message(
    const MSG& message) noexcept {
    if (message.message == WM_RBUTTONUP && community_reward_pressed_slot_ != 0) {
        const std::uintptr_t pressed = community_reward_pressed_slot_;
        community_reward_pressed_slot_ = 0;
        return dispatch_tnt_buff_slot_right_mouse(pressed, false);
    }
    if (message.message != WM_RBUTTONDOWN) {
        return false;
    }

    view_state& state = views_[view_index(ipc::feature_id::community_quests)];
    if (!state.user_visible || state.visible_group != community_task_group ||
        state.active_count == 0) {
        return false;
    }
    POINT mouse{
        static_cast<SHORT>(LOWORD(message.lParam)),
        static_cast<SHORT>(HIWORD(message.lParam))};
    POINT cursor{};
    if (message.hwnd != nullptr && ::GetCursorPos(&cursor) != FALSE &&
        ::ScreenToClient(message.hwnd, &cursor) != FALSE) {
        mouse = cursor;
    }

    for (std::size_t index = 0; index < state.active_count; ++index) {
        const ui::wire::widget_record& record = state.rendering[index];
        if (record.kind != ui::widget_kind::icon_slot ||
            record.visual_style != static_cast<std::uint32_t>(
                ui::slot_content_kind::buff_card) ||
            (record.flags & ui::wire::widget_visible) == 0) {
            continue;
        }
        // Mouse input arrives between commits, so the slot has to be checked
        // rather than assumed - the dispatch below reaches into the client.
        const std::uintptr_t slot = node_still_live(state.native_nodes[index])
            ? state.native_nodes[index].object
            : std::uintptr_t{0};
        stock_widget_border border{};
        if (slot == 0 || !widget_effectively_visible(slot) ||
            !absolute_widget_border(slot, border) ||
            mouse.x < border.left || mouse.x >= border.right ||
            mouse.y < border.top || mouse.y >= border.bottom) {
            continue;
        }
        if (dispatch_tnt_buff_slot_right_mouse(slot, true)) {
            community_reward_pressed_slot_ = slot;
            return true;
        }
    }
    return false;
}

void native_ui_renderer::select_community_tab(std::uint8_t group) noexcept {
    if (group != community_task_group && group != community_progress_group) {
        return;
    }
    view_state& state = views_[view_index(ipc::feature_id::community_quests)];
    if (state.visible_group == group || state.active_count == 0) {
        return;
    }
    const std::uint8_t previous = state.visible_group;
    state.visible_group = group;
    if (!commit_records(
            ipc::feature_id::community_quests,
            state,
            state.active.data(),
            state.active_count)) {
        state.visible_group = previous;
    }
}

void native_ui_renderer::select_community_row(std::uint8_t row) noexcept {
    if (row >= 3U) {
        return;
    }
    view_state& state = views_[view_index(ipc::feature_id::community_quests)];
    if (state.selected_row == row || state.active_count == 0) {
        return;
    }
    bool row_exists = false;
    for (std::size_t index = 0; index < state.active_count; ++index) {
        if (state.active[index].action == action_community_first_row + row) {
            row_exists = true;
            break;
        }
    }
    if (!row_exists) {
        return;
    }
    const std::uint8_t previous = state.selected_row;
    state.selected_row = row;
    if (!commit_records(
            ipc::feature_id::community_quests,
            state,
            state.active.data(),
            state.active_count)) {
        state.selected_row = previous;
    }
}

void native_ui_renderer::select_specialist_set(
    std::uint8_t set_index,
    std::uint32_t transport_id) noexcept {
    if ((set_index != 1U && set_index != 2U) || transport_id == 0) {
        return;
    }
    for (specialist_selector_state& selector : specialist_selectors_) {
        if (selector.window == 0 || selector.transport_id != transport_id ||
            (set_index == 2U && !selector.second_unlocked)) {
            continue;
        }
        selector.active_set = set_index;
        (void)sync_specialist_selector(selector, true);
    }
    if (specialist_model_transport_id_ == transport_id) {
        specialist_model_active_set_ = set_index;
    }
}

void native_ui_renderer::release_specialist_selector(
    specialist_selector_state& selector) noexcept {
    release_tnt_tree(
        selector.native_nodes.data(),
        selector.native_nodes.size(),
        selector.root_lease);
    selector = {};
    selector.active_set = 1;
    selector.second_unlocked = true;
}

void native_ui_renderer::park_specialist_selector(
    specialist_selector_state& selector) noexcept {
    for (native_widget_node& node : selector.native_nodes) {
        if (node.object != 0) {
            (void)stock_widget_view(node.object).set_visible(false);
            (void)stock_widget_view(node.object).set_handling_click(false);
        }
    }
    selector.templates = {};
    selector.rendering = {};
    selector.window = 0;
    selector.vtable = 0;
    selector.transport_id = 0;
    selector.active_set = 1;
    selector.second_unlocked = true;
    selector.templates_valid = false;
    selector.rendering_valid = false;
    selector.last_draw_tick = 0;
}

native_ui_renderer::specialist_selector_state*
native_ui_renderer::selector_for_window(
    std::uintptr_t window,
    bool allocate) noexcept {
    if (window == 0) {
        return nullptr;
    }
    specialist_selector_state* empty = nullptr;
    const std::uint64_t now = ::GetTickCount64();
    for (specialist_selector_state& selector : specialist_selectors_) {
        if (selector.window == window) {
            return &selector;
        }
        if (selector.window == 0) {
            if (empty == nullptr) {
                empty = &selector;
            }
            continue;
        }
        std::uintptr_t vtable = 0;
        bool visible = false;
        const bool stale = selector.last_draw_tick != 0 &&
            now - selector.last_draw_tick > specialist_stale_draw_ms;
        if (!native_memory::read_pointer(selector.window, vtable) ||
            vtable != selector.vtable || !stock_widget_view(selector.window).live() ||
            !stock_widget_view(selector.window).visible(visible) || !visible || stale) {
            park_specialist_selector(selector);
            if (empty == nullptr) {
                empty = &selector;
            }
        }
    }
    if (!allocate || empty == nullptr) {
        return nullptr;
    }
    empty->window = window;
    return empty;
}

bool native_ui_renderer::sync_specialist_selector(
    specialist_selector_state& selector,
    bool force) noexcept {
    std::uintptr_t current_vtable = 0;
    std::uintptr_t current_parent = 0;
    stock_widget_border window_border{};
    bool visible = false;
    const std::uint64_t now = ::GetTickCount64();
    if (selector.window == 0 || selector.vtable == 0 || selector.parent == 0 ||
        selector.transport_id == 0 || !selector.templates_valid ||
        selector.last_draw_tick == 0 ||
        now - selector.last_draw_tick > specialist_stale_draw_ms ||
        !native_memory::read_pointer(selector.window, current_vtable) ||
        current_vtable != selector.vtable || !stock_widget_view(selector.window).live() ||
        !stock_widget_view(selector.window).visible(visible) || !visible ||
        !stock_widget_view(selector.window).parent(current_parent) ||
        current_parent != selector.parent ||
        !stock_widget_view(selector.parent).live(true) ||
        !stock_widget_view(selector.window).border(window_border)) {
        return false;
    }

    std::array<ui::wire::widget_record, 2> desired = selector.templates;
    const std::int32_t first_size = selector.active_set == 1U ? 28 : 24;
    const std::int32_t second_size = selector.active_set == 2U ? 28 : 24;
    const std::int32_t left = window_border.right;
    const std::int32_t top = window_border.top + specialist_selector_top;
    desired[0].rectangle = {left, top, first_size, first_size};
    desired[1].rectangle = {
        left,
        top + first_size + specialist_selector_gap,
        second_size,
        second_size};
    desired[0].action_argument = selector.transport_id;
    desired[1].action_argument = selector.transport_id;
    desired[0].flags |= ui::wire::widget_visible | ui::wire::widget_enabled;
    desired[1].flags |= ui::wire::widget_visible;
    if (selector.second_unlocked) {
        desired[1].flags |= ui::wire::widget_enabled;
    } else {
        desired[1].flags &= ~ui::wire::widget_enabled;
    }
    desired[0].visual_style = static_cast<std::uint32_t>(
        selector.active_set == 1U
            ? ui::button_skin::specialist_active
            : ui::button_skin::specialist_inactive);
    desired[1].visual_style = static_cast<std::uint32_t>(
        !selector.second_unlocked
            ? ui::button_skin::specialist_locked
            : (selector.active_set == 2U
                ? ui::button_skin::specialist_active
                : ui::button_skin::specialist_inactive));

    const bool changed = !selector.rendering_valid ||
        std::memcmp(
            desired.data(),
            selector.rendering.data(),
            sizeof(desired)) != 0;
    if ((force || changed) && !commit_tnt_tree_under(
            ipc::feature_id::specialist_build_sets,
            selector.parent,
            desired.data(),
            desired.size(),
            selector.native_nodes.data(),
            selector.native_nodes.size(),
            selector.root_lease,
            handle_specialist_action)) {
        return false;
    }
    if (force || changed) {
        selector.rendering = desired;
        selector.rendering_valid = true;
    }

    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    move_widget_after(
        base,
        selector.parent,
        selector.native_nodes[0].object,
        selector.window);
    move_widget_after(
        base,
        selector.parent,
        selector.native_nodes[1].object,
        selector.native_nodes[0].object);
    return true;
}

void native_ui_renderer::reconcile_hud_visibility() noexcept {
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    std::uintptr_t parent = 0;
    std::uintptr_t battle_pass = 0;
    stock_widget_border parent_border{};
    stock_widget_border battle_pass_border{};
    bool battle_pass_visible = false;
    const bool anchored = base != 0 && bottom_button_anchor(
            base, parent, battle_pass, parent_border, battle_pass_border) &&
        stock_widget_view(battle_pass).visible(battle_pass_visible);
    const bool in_world = anchored && current_player_character_id() > 0 &&
        battle_pass_visible;
    const std::int8_t next_state = in_world ? 1 : 0;
    const bool entered_world = hud_world_state_ != 1 && next_state == 1;
    bool layout_changed = false;
    ui::bounds next_community_bounds{};
    ui::bounds next_timer_bounds{};
    if (anchored) {
        const ui::bounds battle_pass_bounds{
            battle_pass_border.left,
            battle_pass_border.top,
            battle_pass_border.width(),
            battle_pass_border.height()};
        if (calculate_hud_layout(
                parent,
                battle_pass,
                battle_pass_bounds,
                next_community_bounds,
                next_timer_bounds)) {
            layout_changed = !hud_layout_valid_ ||
                !same_bounds(next_community_bounds, hud_community_bounds_) ||
                !same_bounds(next_timer_bounds, hud_timer_bounds_);
            position_qnaml_prompt_strip(base, parent, next_timer_bounds);
        }

        // Reports nothing for a node the client has since destroyed, so the
        // reorder below is skipped and the mismatch check treats it as missing -
        // which is what drives the rebuild.
        const auto button_for_action = [](view_state& state, std::uint32_t action) noexcept {
            for (std::size_t index = 0; index < state.active_count; ++index) {
                if (state.active[index].action == action) {
                    return node_still_live(state.native_nodes[index])
                        ? state.native_nodes[index].object
                        : std::uintptr_t{0};
                }
            }
            return std::uintptr_t{0};
        };
        move_widget_to_end(
            base,
            parent,
            button_for_action(views_[0], action_toggle_community_quests));
        move_widget_to_end(
            base,
            parent,
            button_for_action(views_[1], action_toggle_status_timers));
    }

    const auto button_state_mismatch = [in_world](
        view_state& state,
        std::uint32_t action) noexcept {
        for (std::size_t index = 0; index < state.active_count; ++index) {
            if (state.active[index].action != action) {
                continue;
            }
            const std::uintptr_t button = node_still_live(state.native_nodes[index])
                ? state.native_nodes[index].object
                : std::uintptr_t{0};
            bool visible = false;
            bool handling_click = false;
            return button == 0 ||
                !stock_widget_view(button).visible(visible) ||
                !stock_widget_view(button).handling_click(handling_click) ||
                visible != in_world || handling_click != in_world;
        }
        return false;
    };
    const bool button_state_changed =
        button_state_mismatch(views_[0], action_toggle_community_quests) ||
        button_state_mismatch(views_[1], action_toggle_status_timers);
    if (hud_world_state_ == next_state && !layout_changed && !button_state_changed) {
        return;
    }
    hud_world_state_ = next_state;
    if (entered_world) {
        (void)send_client_packet(
            community_snapshot_request.data(), community_snapshot_request.size());
        (void)send_client_packet(
            timer_snapshot_request.data(), timer_snapshot_request.size());
    }
    if (current_player_character_id() <= 0) {
        for (std::size_t index = 0; index < 2; ++index) {
            views_[index].user_visible = false;
            views_[index].activation_order = 0;
        }
    }
    for (std::size_t index = 0; index < 2; ++index) {
        view_state& state = views_[index];
        if (state.active_count == 0) {
            continue;
        }
        const ipc::feature_id feature = index == 0
            ? ipc::feature_id::community_quests
            : ipc::feature_id::status_timers;
        (void)commit_records(
            feature, state, state.active.data(), state.active_count);
    }
    if (anchored) {
        position_qnaml_prompt_strip(base, parent, next_timer_bounds);
        const auto raise_button = [base, parent](
            view_state& state,
            std::uint32_t action) noexcept {
            for (std::size_t index = 0; index < state.active_count; ++index) {
                if (state.active[index].action == action) {
                    if (node_still_live(state.native_nodes[index])) {
                        move_widget_to_end(base, parent, state.native_nodes[index].object);
                    }
                    return;
                }
            }
        };
        raise_button(views_[0], action_toggle_community_quests);
        raise_button(views_[1], action_toggle_status_timers);
    }
}

void native_ui_renderer::capture_specialist_window(std::uintptr_t window) noexcept {
    std::uintptr_t vtable = 0;
    std::uintptr_t parent = 0;
    std::uint32_t transport_id = 0;
    if (window == 0 || !stock_widget_view(window).live() ||
        !native_memory::read_pointer(window, vtable) || vtable == 0 ||
        !stock_widget_view(window).parent(parent) || parent == 0 ||
        !stock_widget_view(parent).live(true) ||
        !read_specialist_transport_id(window, transport_id)) {
        return;
    }
    specialist_selector_state* selector = selector_for_window(window, true);
    if (selector == nullptr) {
        return;
    }
    if (selector->parent != 0 && selector->parent != parent) {
        release_tnt_tree(
            selector->native_nodes.data(),
            selector->native_nodes.size(),
            selector->root_lease);
        selector->rendering_valid = false;
    }
    selector->window = window;
    selector->vtable = vtable;
    selector->parent = parent;
    if (selector->transport_id != transport_id) {
        selector->transport_id = transport_id;
        selector->active_set = 1;
        selector->second_unlocked = true;
        selector->rendering_valid = false;
    }

    view_state& model = views_[view_index(ipc::feature_id::specialist_build_sets)];
    if (model.active_count == 2U) {
        std::copy_n(model.active.begin(), 2, selector->templates.begin());
        selector->templates_valid = true;
    }
    if (specialist_model_valid_ &&
        (specialist_model_transport_id_ == 0 ||
         specialist_model_transport_id_ == transport_id)) {
        selector->active_set = specialist_model_active_set_;
        selector->second_unlocked = specialist_model_second_unlocked_;
    }
    (void)sync_specialist_selector(*selector, false);
}

void native_ui_renderer::draw_specialist_window(std::uintptr_t window) noexcept {
    capture_specialist_window(window);
    specialist_selector_state* selector = selector_for_window(window, false);
    if (selector == nullptr) {
        return;
    }
    selector->last_draw_tick = ::GetTickCount64();
    (void)sync_specialist_selector(*selector, false);
}

void native_ui_renderer::reconcile_specialist_build_selector() noexcept {
    const std::uint64_t now = ::GetTickCount64();
    for (specialist_selector_state& selector : specialist_selectors_) {
        if (selector.window == 0) {
            continue;
        }
        std::uintptr_t vtable = 0;
        std::uintptr_t parent = 0;
        bool visible = false;
        const bool stale = selector.last_draw_tick != 0 &&
            now - selector.last_draw_tick > specialist_stale_draw_ms;
        const bool live = native_memory::read_pointer(selector.window, vtable) &&
            vtable == selector.vtable && stock_widget_view(selector.window).live() &&
            stock_widget_view(selector.window).parent(parent) &&
            parent == selector.parent && stock_widget_view(parent).live(true) &&
            stock_widget_view(selector.window).visible(visible) && visible;
        if (!live || stale) {
            park_specialist_selector(selector);
            continue;
        }
        (void)sync_specialist_selector(selector, false);
    }
}

} // namespace arcane::agent
