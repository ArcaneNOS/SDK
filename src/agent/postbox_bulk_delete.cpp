#include "postbox_bulk_delete.hpp"

#include <Windows.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

#include <arcane/contracts/postbox_bulk_delete_contract.hpp>
#include <arcane/ipc/protocol.hpp>
#include <arcane/ui/components.hpp>
#include <arcane/ui/wire.hpp>

#include "client_packet_sender.hpp"
#include "feature_gate.hpp"
#include "hooking/relative_call.hpp"
#include "native_memory.hpp"
#include "postbox_parcel_protocol.hpp"
#include "stock_widget_view.hpp"
#include "tnt_native_backend.hpp"

namespace arcane::agent {
namespace {

using namespace contracts::postbox_bulk_delete;

constexpr std::uint32_t delete_all_action = 0x0901U;
constexpr ULONGLONG confirmation_duration_ms = 4'000U;
constexpr ULONGLONG acknowledgement_timeout_ms = 10'000U;
constexpr ULONGLONG completion_message_duration_ms = 2'500U;
constexpr std::int32_t button_width = 84;
constexpr std::int32_t button_height = 21;
constexpr std::int32_t header_right_padding = 4;
constexpr std::int32_t header_bottom_gap = 2;

enum class delete_state : std::uint8_t {
    idle = 0,
    armed,
    deleting,
    completed,
    failed,
};

struct control_state final {
    std::array<native_widget_node, 1> nodes{};
    std::uintptr_t parent_lease = 0;
};

alignas(4) volatile LONG parcel_slots_low = 0;
alignas(4) volatile LONG parcel_slots_high = 0;
alignas(4) volatile LONG reset_epoch = 0;
alignas(4) volatile LONG constructor_hook_state = 0;

extern "C" {
std::uintptr_t arcane_postbox_page_constructor_original = 0;
}

// These fields are reconciled only from the stock UI thread.
control_state controls{};
delete_state state = delete_state::idle;
std::uint64_t target_slots = 0;
std::uint32_t target_count = 0;
std::uint32_t completed_count = 0;
ULONGLONG state_deadline = 0;
LONG applied_reset_epoch = 0;

[[nodiscard]] bool read_pointer(
    std::uintptr_t address,
    std::uintptr_t& output) noexcept {
    return native_memory::read_pointer(address, output);
}

[[nodiscard]] bool exact_widget(
    std::uintptr_t base,
    std::uintptr_t widget,
    std::uint32_t vtable_rva,
    std::size_t required_size) noexcept {
    std::uintptr_t vtable = 0;
    return widget != 0 && native_memory::has_access(widget, required_size, true) &&
        read_pointer(widget, vtable) && vtable == base + vtable_rva;
}

[[nodiscard]] bool static_contract_valid(std::uintptr_t base) noexcept {
    std::uintptr_t root_class = 0;
    std::uintptr_t page_class = 0;
    std::uintptr_t list_class = 0;
    return native_memory::has_access(base + root_global_rva, sizeof(std::uintptr_t), false) &&
        read_pointer(base + root_class_pointer_rva, root_class) &&
        root_class == base + root_vtable_rva &&
        read_pointer(base + page_class_pointer_rva, page_class) &&
        page_class == base + page_vtable_rva &&
        read_pointer(base + list_class_pointer_rva, list_class) &&
        list_class == base + list_vtable_rva;
}

[[nodiscard]] bool resolve_received_list_from_page(
    std::uintptr_t base,
    std::uintptr_t page,
    std::uintptr_t& received_list) noexcept {
    received_list = 0;
    std::uintptr_t list_parent = 0;
    if (!exact_widget(base, page, page_vtable_rva, page_required_size) ||
        !read_pointer(page + received_list_offset, received_list) ||
        !exact_widget(base, received_list, list_vtable_rva, list_required_size) ||
        !stock_widget_view(received_list).parent(list_parent) || list_parent != page) {
        received_list = 0;
        return false;
    }
    return true;
}

[[nodiscard]] bool resolve_postbox_page(
    std::uintptr_t base,
    std::uintptr_t& root,
    std::uintptr_t& page,
    std::uintptr_t& received_list) noexcept {
    root = 0;
    page = 0;
    received_list = 0;
    std::uintptr_t page_parent = 0;
    if (!read_pointer(base + root_global_rva, root) ||
        !exact_widget(base, root, root_vtable_rva, root_required_size) ||
        !read_pointer(root + postbox_page_offset, page) ||
        !exact_widget(base, page, page_vtable_rva, page_required_size) ||
        !stock_widget_view(page).parent(page_parent) || page_parent != root ||
        !resolve_received_list_from_page(base, page, received_list)) {
        root = 0;
        page = 0;
        received_list = 0;
        return false;
    }
    return true;
}

[[nodiscard]] std::uint64_t observed_slots() noexcept {
    const auto low = static_cast<std::uint32_t>(
        ::InterlockedCompareExchange(&parcel_slots_low, 0, 0));
    const auto high = static_cast<std::uint32_t>(
        ::InterlockedCompareExchange(&parcel_slots_high, 0, 0));
    return static_cast<std::uint64_t>(low) |
        (static_cast<std::uint64_t>(high) << 32U);
}

void set_slot(std::uint8_t slot, bool present) noexcept {
    if (slot < 32U) {
        const LONG mask = static_cast<LONG>(std::uint32_t{1} << slot);
        if (present) {
            (void)::InterlockedOr(&parcel_slots_low, mask);
        } else {
            (void)::InterlockedAnd(&parcel_slots_low, ~mask);
        }
        return;
    }
    const LONG mask = static_cast<LONG>(std::uint32_t{1} << (slot - 32U));
    if (present) {
        (void)::InterlockedOr(&parcel_slots_high, mask);
    } else {
        (void)::InterlockedAnd(&parcel_slots_high, ~mask);
    }
}

void reset_batch_state() noexcept {
    state = delete_state::idle;
    target_slots = 0;
    target_count = 0;
    completed_count = 0;
    state_deadline = 0;
}

void hide_controls() noexcept {
    native_widget_node& button = controls.nodes[0];
    if (button.object != 0 && button.parent == controls.parent_lease &&
        stock_widget_view(button.object).live(true)) {
        (void)stock_widget_view(button.object).set_handling_click(false);
        (void)stock_widget_view(button.object).set_visible(false);
    }
}

void set_record_text(ui::wire::widget_record& record, const char* text) noexcept {
    if (text != nullptr) {
        (void)::strncpy_s(record.text.data(), record.text.size(), text, _TRUNCATE);
    }
}

void begin_confirmation(ULONGLONG now) noexcept {
    if (observed_slots() == 0) {
        state = delete_state::completed;
        state_deadline = now + completion_message_duration_ms;
        return;
    }
    state = delete_state::armed;
    state_deadline = now + confirmation_duration_ms;
}

void local_delete_action(std::uint32_t action, std::uint32_t) noexcept {
    if (action != delete_all_action ||
        !feature_enabled(ipc::feature_id::postbox_bulk_delete)) {
        return;
    }

    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    std::uintptr_t root = 0;
    std::uintptr_t page = 0;
    std::uintptr_t received_list = 0;
    bool root_visible = false;
    bool page_visible = false;
    bool list_visible = false;
    const native_widget_node& button = controls.nodes[0];
    if (base == 0 || !resolve_postbox_page(base, root, page, received_list) ||
        page != controls.parent_lease || button.object == 0 || button.parent != page ||
        button.action.action != delete_all_action ||
        !stock_widget_view(root).visible(root_visible) || !root_visible ||
        !stock_widget_view(page).visible(page_visible) || !page_visible ||
        !stock_widget_view(received_list).visible(list_visible) || !list_visible ||
        !stock_widget_view(button.object).live(true)) {
        return;
    }

    const ULONGLONG now = ::GetTickCount64();
    if (state == delete_state::armed && now <= state_deadline) {
        target_slots = observed_slots();
        target_count = static_cast<std::uint32_t>(std::popcount(target_slots));
        completed_count = 0;
        if (target_count == 0) {
            state = delete_state::completed;
            state_deadline = now + completion_message_duration_ms;
        } else {
            std::array<char, 16> packet{};
            std::size_t packet_size = 0;
            if (!format_parcel_delete_all_packet(packet, packet_size) ||
                !send_client_packet(packet.data(), packet_size)) {
                state = delete_state::failed;
                state_deadline = 0;
                return;
            }
            state = delete_state::deleting;
            state_deadline = now + acknowledgement_timeout_ms;
        }
        return;
    }
    if (state == delete_state::idle || state == delete_state::failed ||
        (state == delete_state::armed && now > state_deadline)) {
        begin_confirmation(now);
    }
}

void process_delete_batch(ULONGLONG now) noexcept {
    if (state == delete_state::armed && now > state_deadline) {
        state = delete_state::idle;
        state_deadline = 0;
        return;
    }
    if (state == delete_state::completed && now > state_deadline) {
        state = delete_state::idle;
        state_deadline = 0;
        return;
    }
    if (state == delete_state::failed && observed_slots() == 0) {
        state = delete_state::completed;
        state_deadline = now + completion_message_duration_ms;
        return;
    }
    if (state != delete_state::deleting) {
        return;
    }

    const std::uint64_t remaining = target_slots & observed_slots();
    completed_count = target_count -
        static_cast<std::uint32_t>(std::popcount(remaining));
    if (remaining == 0) {
        state = delete_state::completed;
        state_deadline = now + completion_message_duration_ms;
        return;
    }
    if (now > state_deadline) {
        state = delete_state::failed;
        state_deadline = 0;
    }
}

[[nodiscard]] bool render_button(
    std::uintptr_t page,
    std::uintptr_t received_list,
    bool visible) noexcept {
    stock_widget_border list_bounds{};
    if (!stock_widget_view(received_list).border(list_bounds) ||
        list_bounds.width() < button_width + header_right_padding ||
        list_bounds.top < button_height + header_bottom_gap) {
        return false;
    }

    const std::uint32_t parcel_count =
        static_cast<std::uint32_t>(std::popcount(observed_slots()));
    char label[64]{};
    bool enabled = false;
    switch (state) {
    case delete_state::armed:
        (void)::sprintf_s(label, "Confirm (%lu)",
            static_cast<unsigned long>(parcel_count));
        enabled = parcel_count != 0;
        break;
    case delete_state::deleting:
        (void)::sprintf_s(label, "Deleting %lu/%lu",
            static_cast<unsigned long>(completed_count),
            static_cast<unsigned long>(target_count));
        break;
    case delete_state::completed:
        (void)::strcpy_s(label, "Deleted");
        break;
    case delete_state::failed:
        (void)::strcpy_s(label, "Retry delete");
        enabled = parcel_count != 0;
        break;
    case delete_state::idle:
    default:
        if (parcel_count == 0) {
            (void)::strcpy_s(label, "Delete all");
        } else {
            (void)::strcpy_s(label, "Delete all");
            enabled = true;
        }
        break;
    }

    ui::wire::widget_record record{};
    record.id = {1U, 1U};
    record.kind = ui::widget_kind::text_button;
    record.flags = static_cast<std::uint16_t>(
        (visible ? ui::wire::widget_visible : 0U) |
        (visible && enabled ? ui::wire::widget_enabled : 0U));
    record.rectangle = {
        static_cast<std::int32_t>(list_bounds.right) - header_right_padding - button_width,
        static_cast<std::int32_t>(list_bounds.top) - button_height - header_bottom_gap,
        button_width,
        button_height,
    };
    record.action = delete_all_action;
    record.visual_style = static_cast<std::uint32_t>(ui::button_skin::postbox_header);
    set_record_text(record, label);

    return commit_tnt_tree_under(
        ipc::feature_id::postbox_bulk_delete,
        page,
        &record,
        1U,
        controls.nodes.data(),
        controls.nodes.size(),
        controls.parent_lease,
        local_delete_action);
}

extern "C" void __stdcall arcane_initialize_postbox_page(
    std::uintptr_t page) noexcept {
    if (!feature_enabled(ipc::feature_id::postbox_bulk_delete) || page == 0) {
        return;
    }
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    std::uintptr_t received_list = 0;
    if (base != 0 && resolve_received_list_from_page(
            base, page, received_list)) {
        // The stock parent is still hidden at this point. Marking the child
        // visible now makes it participate in the page's very first paint.
        (void)render_button(page, received_list, true);
    }
}

extern "C" __declspec(naked) void arcane_postbox_page_constructor_hook() {
    __asm {
        call dword ptr [arcane_postbox_page_constructor_original]
        pushfd
        pushad
        push eax
        call arcane_initialize_postbox_page
        popad
        popfd
        ret
    }
}

} // namespace

bool initialize_postbox_bulk_delete() noexcept {
    const LONG current = ::InterlockedCompareExchange(&constructor_hook_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }

    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || !static_contract_valid(base)) {
        ::InterlockedExchange(&constructor_hook_state, 0);
        return false;
    }

    hooking::relative_call_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(
        base + page_constructor_callsite_rva);
    specification.hook = arcane_postbox_page_constructor_hook;
    specification.expected_original = base + page_constructor_rva;
    specification.expected = page_constructor_callsite_signature;
    if (!hooking::install_relative_call(
            specification, arcane_postbox_page_constructor_original)) {
        ::InterlockedExchange(&constructor_hook_state, 0);
        return false;
    }
    ::InterlockedExchange(&constructor_hook_state, 2);
    return true;
}

void observe_postbox_packet(std::string_view packet) noexcept {
    parcel_update update{};
    if (!parse_parcel_update(packet, update)) {
        return;
    }
    const bool present = update.kind == parcel_update_kind::present;
    set_slot(update.slot, present);
}

void sync_postbox_bulk_delete_ui() noexcept {
    const LONG observed_reset = ::InterlockedCompareExchange(&reset_epoch, 0, 0);
    if (applied_reset_epoch != observed_reset) {
        reset_batch_state();
        applied_reset_epoch = observed_reset;
    }

    if (!feature_enabled(ipc::feature_id::postbox_bulk_delete)) {
        reset_batch_state();
        hide_controls();
        return;
    }

    const ULONGLONG now = ::GetTickCount64();
    process_delete_batch(now);

    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    std::uintptr_t root = 0;
    std::uintptr_t page = 0;
    std::uintptr_t received_list = 0;
    if (base == 0 || !resolve_postbox_page(base, root, page, received_list)) {
        hide_controls();
        return;
    }
    // Keep the child prepared while the stock Postbox page is hidden. Its
    // parent controls actual painting, so this does not leak into other shop
    // pages and removes the delayed insertion even if the page predates the
    // constructor hook (for example, after a late feature handshake).
    if (!render_button(page, received_list, true)) {
        hide_controls();
    }
}

void reset_postbox_bulk_delete() noexcept {
    ::InterlockedExchange(&parcel_slots_low, 0);
    ::InterlockedExchange(&parcel_slots_high, 0);
    ::InterlockedExchange(&reset_epoch, 0);
    applied_reset_epoch = 0;
    controls = {};
    reset_batch_state();
}

void notify_postbox_connection_closed() noexcept {
    ::InterlockedExchange(&parcel_slots_low, 0);
    ::InterlockedExchange(&parcel_slots_high, 0);
    (void)::InterlockedIncrement(&reset_epoch);
}

} // namespace arcane::agent
