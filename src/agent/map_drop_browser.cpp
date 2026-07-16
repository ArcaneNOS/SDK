#include "map_drop_browser.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

#include <arcane/contracts/map_drop_browser_contract.hpp>
#include <arcane/ipc/protocol.hpp>
#include <arcane/ui/components.hpp>
#include <arcane/ui/wire.hpp>

#include "client_packet_sender.hpp"
#include "feature_gate.hpp"
#include "native_memory.hpp"
#include "stock_widget_view.hpp"
#include "tnt_native_backend.hpp"
#include "ui_thread_dispatcher.hpp"

namespace arcane::agent {
namespace {

using namespace contracts::map_drop_browser;

constexpr std::size_t maximum_rows = 1024U;
constexpr std::size_t rows_per_page = 6U;
constexpr std::size_t name_capacity = 112U;
constexpr std::size_t node_capacity = 48U;
constexpr std::uint32_t action_close = 0xD001U;
constexpr std::uint32_t action_previous = 0xD002U;
constexpr std::uint32_t action_next = 0xD003U;
constexpr std::uint32_t action_refresh = 0xD004U;
constexpr std::uint32_t text_white = 0xFFFFFFFFU;
constexpr std::uint32_t text_warm = 0xFFE5D7B7U;
constexpr std::uint32_t text_muted = 0xFFA8A79CU;
constexpr std::uint32_t text_accent = 0xFFFFD46AU;
constexpr std::uint32_t text_progress = 0xFF84A2FFU;

struct drop_row final {
    std::uint32_t item_vnum = 0;
    std::uint32_t amount = 0;
    std::uint32_t chance_basis_points = 0;
    bool map_drop = false;
    std::array<char, name_capacity> item_name{};
    std::array<char, name_capacity> source_name{};
};

enum class browser_phase : std::uint8_t {
    idle,
    loading,
    ready,
    failed,
};

SRWLOCK packet_lock = SRWLOCK_INIT;
std::array<drop_row, maximum_rows> staging_rows{};
std::array<drop_row, maximum_rows> published_rows{};
std::size_t staging_count = 0;
std::size_t published_count = 0;
std::size_t expected_count = 0;
std::int32_t staging_map_id = 0;
std::int32_t published_map_id = 0;
std::array<char, name_capacity> staging_map_name{};
std::array<char, name_capacity> published_map_name{};
std::uint64_t packet_revision = 0;
bool collecting = false;
bool packet_failed = false;
bool map_invalidated = false;

std::array<drop_row, maximum_rows> rows{};
std::size_t row_count = 0;
std::size_t current_page = 0;
std::array<char, name_capacity> map_name{};
std::uint64_t rendered_packet_revision = 0;
browser_phase phase = browser_phase::idle;
bool visible = false;
std::array<native_widget_node, node_capacity> nodes{};
std::uintptr_t root_lease = 0;

[[nodiscard]] bool parse_integer(std::string_view token, std::uint32_t& output) noexcept {
    if (token.empty()) {
        return false;
    }
    std::uint32_t value = 0;
    const auto result = std::from_chars(token.data(), token.data() + token.size(), value);
    if (result.ec != std::errc{} || result.ptr != token.data() + token.size()) {
        return false;
    }
    output = value;
    return true;
}

[[nodiscard]] bool parse_integer(std::string_view token, std::int32_t& output) noexcept {
    if (token.empty()) {
        return false;
    }
    std::int32_t value = 0;
    const auto result = std::from_chars(token.data(), token.data() + token.size(), value);
    if (result.ec != std::errc{} || result.ptr != token.data() + token.size()) {
        return false;
    }
    output = value;
    return true;
}

[[nodiscard]] std::size_t split_tokens(
    std::string_view packet,
    std::array<std::string_view, 8>& tokens) noexcept {
    std::size_t count = 0;
    std::size_t cursor = 0;
    while (cursor < packet.size() && count < tokens.size()) {
        cursor = packet.find_first_not_of(" \t\r\n\0", cursor);
        if (cursor == std::string_view::npos) {
            break;
        }
        const std::size_t end = packet.find_first_of(" \t\r\n\0", cursor);
        tokens[count++] = packet.substr(
            cursor, end == std::string_view::npos ? packet.size() - cursor : end - cursor);
        if (end == std::string_view::npos) {
            break;
        }
        cursor = end + 1U;
    }
    return count;
}

[[nodiscard]] int hex_value(char value) noexcept {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    return -1;
}

template <std::size_t Capacity>
[[nodiscard]] bool decode_hex(
    std::string_view encoded,
    std::array<char, Capacity>& output) noexcept {
    output.fill('\0');
    if ((encoded.size() & 1U) != 0 || encoded.size() / 2U >= output.size()) {
        return false;
    }
    for (std::size_t index = 0; index < encoded.size(); index += 2U) {
        const int high = hex_value(encoded[index]);
        const int low = hex_value(encoded[index + 1U]);
        if (high < 0 || low < 0) {
            output.fill('\0');
            return false;
        }
        output[index / 2U] = static_cast<char>((high << 4) | low);
    }
    return true;
}

void set_record_text(ui::wire::widget_record& record, const char* value) noexcept {
    record.text.fill('\0');
    if (value != nullptr) {
        (void)::strncpy_s(record.text.data(), record.text.size(), value, _TRUNCATE);
    }
}

[[nodiscard]] ui::wire::widget_record make_record(
    std::uint32_t slot,
    std::uint32_t parent,
    ui::widget_kind kind,
    ui::bounds bounds,
    bool shown = true,
    bool enabled = true) noexcept {
    ui::wire::widget_record record{};
    record.id = {slot, 1U};
    record.parent = parent == 0 ? ui::widget_id{} : ui::widget_id{parent, 1U};
    record.kind = kind;
    record.flags = static_cast<std::uint16_t>(
        (shown ? ui::wire::widget_visible : 0U) |
        (shown && enabled ? ui::wire::widget_enabled : 0U));
    record.rectangle = bounds;
    return record;
}

void style_label(
    ui::wire::widget_record& record,
    std::uint32_t color,
    std::uint8_t scale = 1U) noexcept {
    record.color = color;
    record.text_scale = scale;
    record.text_font = 4U;
    record.text_effect = 3U;
}

void format_chance(std::uint32_t basis_points, char* output, std::size_t capacity) noexcept {
    basis_points = std::min<std::uint32_t>(basis_points, 10000U);
    if (basis_points == 10000U) {
        (void)::strcpy_s(output, capacity, "100%");
    } else if (basis_points % 100U == 0) {
        (void)::sprintf_s(output, capacity, "%lu%%",
            static_cast<unsigned long>(basis_points / 100U));
    } else if (basis_points % 10U == 0) {
        (void)::sprintf_s(output, capacity, "%lu.%lu%%",
            static_cast<unsigned long>(basis_points / 100U),
            static_cast<unsigned long>((basis_points / 10U) % 10U));
    } else {
        (void)::sprintf_s(output, capacity, "%lu.%02lu%%",
            static_cast<unsigned long>(basis_points / 100U),
            static_cast<unsigned long>(basis_points % 100U));
    }
}

[[nodiscard]] bool render_browser() noexcept {
    std::array<ui::wire::widget_record, node_capacity> records{};
    std::size_t count = 0;
    const auto add = [&](ui::wire::widget_record record) noexcept -> ui::wire::widget_record& {
        records[count] = record;
        return records[count++];
    };

    add(make_record(1, 0, ui::widget_kind::window, {330, 82, 620, 440}, visible));
    auto& title = add(make_record(2, 1, ui::widget_kind::label,
        {8, 5, 574, 20}, visible, false));
    char title_text[150]{};
    if (map_name[0] != '\0') {
        (void)::sprintf_s(title_text, "Map drops - %s", map_name.data());
    } else {
        (void)::strcpy_s(title_text, "Map drops");
    }
    set_record_text(title, title_text);
    style_label(title, text_white, 2U);
    title.text_effect = 1U;

    auto& close = add(make_record(3, 1, ui::widget_kind::graphic_button,
        {596, 4, 20, 20}, visible));
    close.action = action_close;
    close.visual_style = static_cast<std::uint32_t>(ui::button_skin::window_close);

    auto& body = add(make_record(4, 1, ui::widget_kind::panel,
        {8, 32, 604, 358}, visible));
    body.visual_style = static_cast<std::uint32_t>(ui::panel_skin::body);

    auto& header = add(make_record(5, 4, ui::widget_kind::panel,
        {10, 8, 584, 26}, visible));
    header.visual_style = static_cast<std::uint32_t>(ui::panel_skin::row);
    header.color = 0xFFE8E2D6U;
    auto& item_header = add(make_record(6, 5, ui::widget_kind::label,
        {50, 4, 250, 18}, visible, false));
    set_record_text(item_header, "Item");
    style_label(item_header, text_warm);
    auto& chance_header = add(make_record(7, 5, ui::widget_kind::label,
        {310, 4, 96, 18}, visible, false));
    set_record_text(chance_header, "Chance / kill");
    style_label(chance_header, text_warm);
    auto& source_header = add(make_record(8, 5, ui::widget_kind::label,
        {410, 4, 166, 18}, visible, false));
    set_record_text(source_header, "Source");
    style_label(source_header, text_warm);

    const std::size_t page_count = row_count == 0
        ? 1U : (row_count + rows_per_page - 1U) / rows_per_page;
    current_page = std::min(current_page, page_count - 1U);
    const std::size_t first = current_page * rows_per_page;
    for (std::size_t row_index = 0; row_index < rows_per_page; ++row_index) {
        const std::size_t source_index = first + row_index;
        const bool row_visible = visible && phase == browser_phase::ready &&
            source_index < row_count;
        const std::uint32_t panel_id = static_cast<std::uint32_t>(9U + row_index * 5U);
        auto& panel = add(make_record(panel_id, 4, ui::widget_kind::panel,
            {10, 39 + static_cast<std::int32_t>(row_index) * 50, 584, 46}, row_visible));
        panel.visual_style = static_cast<std::uint32_t>(ui::panel_skin::row);
        panel.color = row_index % 2U == 0 ? 0xFFFFFFFFU : 0xFFE8E2D6U;

        const drop_row* row = row_visible ? &rows[source_index] : nullptr;
        auto& icon = add(make_record(panel_id + 1U, panel_id, ui::widget_kind::icon_slot,
            {8, 6, 34, 34}, row_visible));
        icon.resource_id = row == nullptr ? 0U : row->item_vnum;
        icon.amount = row == nullptr ? 1U : row->amount;
        icon.visual_style = static_cast<std::uint32_t>(ui::slot_content_kind::item);

        auto& item = add(make_record(panel_id + 2U, panel_id, ui::widget_kind::label,
            {50, 5, 250, 34}, row_visible, false));
        char item_text[150]{};
        if (row != nullptr) {
            if (row->amount > 1U) {
                (void)::sprintf_s(item_text, "%s x%lu", row->item_name.data(),
                    static_cast<unsigned long>(row->amount));
            } else {
                (void)::strncpy_s(item_text, row->item_name.data(), _TRUNCATE);
            }
        }
        set_record_text(item, item_text);
        style_label(item, text_white);

        auto& chance = add(make_record(panel_id + 3U, panel_id, ui::widget_kind::label,
            {310, 5, 96, 34}, row_visible, false));
        char chance_text[24]{};
        if (row != nullptr) {
            format_chance(row->chance_basis_points, chance_text, sizeof(chance_text));
        }
        set_record_text(chance, chance_text);
        style_label(chance, text_accent);

        auto& source = add(make_record(panel_id + 4U, panel_id, ui::widget_kind::label,
            {410, 5, 166, 34}, row_visible, false));
        set_record_text(source, row == nullptr ? "" : row->source_name.data());
        style_label(source, row != nullptr && row->map_drop ? text_progress : text_muted);
    }

    auto& message = add(make_record(39, 4, ui::widget_kind::label,
        {36, 145, 532, 32},
        visible && (phase != browser_phase::ready || row_count == 0), false));
    const char* message_text = phase == browser_phase::loading ? "Loading map drops..." :
        phase == browser_phase::failed ? "Drop data could not be loaded." :
        phase == browser_phase::ready && row_count == 0 ? "No configured drops on this map." : "";
    set_record_text(message, message_text);
    style_label(message, phase == browser_phase::failed ? text_accent : text_warm);

    auto& refresh = add(make_record(40, 1, ui::widget_kind::text_button,
        {12, 399, 88, 29}, visible, phase != browser_phase::loading));
    refresh.action = action_refresh;
    refresh.visual_style = static_cast<std::uint32_t>(ui::button_skin::native_standard);
    set_record_text(refresh, "Refresh");

    auto& count_label = add(make_record(41, 1, ui::widget_kind::label,
        {110, 404, 180, 20}, visible, false));
    char count_text[64]{};
    if (phase == browser_phase::ready) {
        (void)::sprintf_s(count_text, "%lu drop%s",
            static_cast<unsigned long>(row_count), row_count == 1U ? "" : "s");
    }
    set_record_text(count_label, count_text);
    style_label(count_label, text_muted);

    auto& previous = add(make_record(42, 1, ui::widget_kind::text_button,
        {390, 399, 68, 29}, visible, phase == browser_phase::ready && current_page > 0));
    previous.action = action_previous;
    previous.visual_style = static_cast<std::uint32_t>(ui::button_skin::native_standard);
    set_record_text(previous, "Prev");

    auto& page = add(make_record(43, 1, ui::widget_kind::label,
        {463, 404, 72, 20}, visible, false));
    char page_text[32]{};
    if (phase == browser_phase::ready) {
        (void)::sprintf_s(page_text, "%lu / %lu",
            static_cast<unsigned long>(current_page + 1U),
            static_cast<unsigned long>(page_count));
    }
    set_record_text(page, page_text);
    style_label(page, text_warm);

    auto& next = add(make_record(44, 1, ui::widget_kind::text_button,
        {539, 399, 68, 29}, visible,
        phase == browser_phase::ready && current_page + 1U < page_count));
    next.action = action_next;
    next.visual_style = static_cast<std::uint32_t>(ui::button_skin::native_standard);
    set_record_text(next, "Next");

    return commit_tnt_tree(
        ipc::feature_id::minimap_layout,
        records.data(), count, nodes.data(), nodes.size(), root_lease,
        [](std::uint32_t action, std::uint32_t) noexcept {
            if (action == action_close) {
                (void)close_map_drop_browser();
                return;
            }
            if (action == action_previous && current_page > 0) {
                --current_page;
                (void)render_browser();
                return;
            }
            const std::size_t pages = row_count == 0
                ? 1U : (row_count + rows_per_page - 1U) / rows_per_page;
            if (action == action_next && current_page + 1U < pages) {
                ++current_page;
                (void)render_browser();
                return;
            }
            if (action == action_refresh) {
                phase = browser_phase::loading;
                row_count = 0;
                current_page = 0;
                (void)render_browser();
                constexpr std::string_view request = "arc_mdrops";
                if (!send_client_packet(request.data(), request.size())) {
                    phase = browser_phase::failed;
                    (void)render_browser();
                }
            }
        });
}

[[nodiscard]] bool exact_widget(
    std::uintptr_t base,
    std::uintptr_t widget,
    std::uint32_t expected_vtable,
    std::size_t required_size) noexcept {
    std::uintptr_t vtable = 0;
    return widget != 0 && native_memory::has_access(widget, required_size, false) &&
        native_memory::read_pointer(widget, vtable) && vtable == base + expected_vtable;
}

[[nodiscard]] bool map_name_bounds(stock_widget_border& bounds) noexcept {
    bounds = {};
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    std::uintptr_t minimap = 0;
    std::uintptr_t minimap_vtable = 0;
    if (base == 0 || !native_memory::read_pointer(base + minimap_global_rva, minimap) ||
        !exact_widget(base, minimap, minimap_vtable_rva, minimap_required_size) ||
        !native_memory::read_pointer(minimap, minimap_vtable) ||
        minimap_vtable != base + minimap_vtable_rva) {
        return false;
    }

    bool minimap_visible = false;
    stock_widget_border minimap_bounds{};
    std::array<std::uintptr_t, maximum_minimap_children> children{};
    std::size_t child_count = 0;
    if (!stock_widget_view(minimap).visible(minimap_visible) || !minimap_visible ||
        !stock_widget_view(minimap).border(minimap_bounds) ||
        !stock_widget_view(minimap).children(children, child_count)) {
        return false;
    }

    for (std::size_t index = 0; index < child_count; ++index) {
        const std::uintptr_t child = children[index];
        if (!exact_widget(base, child, map_name_label_vtable_rva,
                map_name_label_required_size)) {
            continue;
        }
        bool label_visible = false;
        stock_widget_border label_bounds{};
        std::uintptr_t parent = 0;
        if (!stock_widget_view(child).parent(parent) || parent != minimap ||
            !stock_widget_view(child).visible(label_visible) || !label_visible ||
            !stock_widget_view(child).border(label_bounds) ||
            label_bounds.top < 0 || label_bounds.bottom > 28 ||
            label_bounds.left < 0 || label_bounds.right > 111 ||
            label_bounds.width() < 40 || label_bounds.height() < 12) {
            continue;
        }
        bounds = {
            static_cast<std::int16_t>(minimap_bounds.left + label_bounds.left),
            static_cast<std::int16_t>(minimap_bounds.top + label_bounds.top),
            static_cast<std::int16_t>(minimap_bounds.left + label_bounds.right),
            static_cast<std::int16_t>(minimap_bounds.top + label_bounds.bottom),
        };
        return true;
    }
    return false;
}

void begin_loading() noexcept {
    visible = true;
    phase = browser_phase::loading;
    row_count = 0;
    current_page = 0;
    map_name.fill('\0');
    (void)render_browser();
    constexpr std::string_view request = "arc_mdrops";
    if (!send_client_packet(request.data(), request.size())) {
        phase = browser_phase::failed;
        (void)render_browser();
    }
}

} // namespace

void observe_map_drop_browser_packet(std::string_view packet) noexcept {
    std::array<std::string_view, 8> tokens{};
    const std::size_t token_count = split_tokens(packet, tokens);
    if (token_count == 0) {
        return;
    }
    if (tokens[0] == "at" || tokens[0] == "c_map" || tokens[0] == "mapout") {
        ::AcquireSRWLockExclusive(&packet_lock);
        collecting = false;
        map_invalidated = true;
        ++packet_revision;
        ::ReleaseSRWLockExclusive(&packet_lock);
        wake_ui_thread_dispatcher();
        return;
    }
    if (tokens[0] == "arc_md_begin") {
        std::int32_t map_id = 0;
        std::uint32_t total = 0;
        std::array<char, name_capacity> decoded_name{};
        const bool valid = token_count == 4 && parse_integer(tokens[1], map_id) &&
            parse_integer(tokens[2], total) && total <= maximum_rows &&
            decode_hex(tokens[3], decoded_name);
        ::AcquireSRWLockExclusive(&packet_lock);
        collecting = valid;
        packet_failed = !valid;
        staging_count = 0;
        expected_count = valid ? total : 0;
        staging_map_id = valid ? map_id : 0;
        staging_map_name = decoded_name;
        ::ReleaseSRWLockExclusive(&packet_lock);
        return;
    }
    if (tokens[0] == "arc_md_row") {
        drop_row row{};
        std::uint32_t source_kind = 0;
        const bool valid = token_count == 7 &&
            parse_integer(tokens[1], row.item_vnum) && row.item_vnum != 0 &&
            parse_integer(tokens[2], row.amount) && row.amount != 0 &&
            parse_integer(tokens[3], row.chance_basis_points) &&
            row.chance_basis_points <= 10000U &&
            parse_integer(tokens[4], source_kind) && source_kind <= 1U &&
            decode_hex(tokens[5], row.item_name) &&
            decode_hex(tokens[6], row.source_name);
        row.map_drop = source_kind == 0U;
        ::AcquireSRWLockExclusive(&packet_lock);
        if (!collecting || !valid || staging_count >= staging_rows.size()) {
            packet_failed = true;
        } else {
            staging_rows[staging_count++] = row;
        }
        ::ReleaseSRWLockExclusive(&packet_lock);
        return;
    }
    if (tokens[0] == "arc_md_end") {
        std::int32_t map_id = 0;
        std::uint32_t total = 0;
        const bool parsed = token_count == 3 && parse_integer(tokens[1], map_id) &&
            parse_integer(tokens[2], total);
        ::AcquireSRWLockExclusive(&packet_lock);
        const bool valid = parsed && collecting && !packet_failed &&
            map_id == staging_map_id && total == expected_count &&
            staging_count == expected_count;
        if (valid) {
            std::copy_n(staging_rows.begin(), staging_count, published_rows.begin());
            published_count = staging_count;
            published_map_id = staging_map_id;
            published_map_name = staging_map_name;
        } else {
            published_count = 0;
            published_map_id = 0;
            published_map_name.fill('\0');
        }
        collecting = false;
        packet_failed = !valid;
        map_invalidated = false;
        ++packet_revision;
        ::ReleaseSRWLockExclusive(&packet_lock);
        wake_ui_thread_dispatcher();
    }
}

void sync_map_drop_browser_ui() noexcept {
    std::uint64_t revision = 0;
    bool invalidated = false;
    bool failed = false;
    ::AcquireSRWLockShared(&packet_lock);
    revision = packet_revision;
    invalidated = map_invalidated;
    failed = packet_failed;
    ::ReleaseSRWLockShared(&packet_lock);
    if (revision == rendered_packet_revision) {
        return;
    }
    rendered_packet_revision = revision;
    if (invalidated) {
        (void)close_map_drop_browser();
        row_count = 0;
        map_name.fill('\0');
        phase = browser_phase::idle;
        return;
    }
    if (!visible) {
        return;
    }

    ::AcquireSRWLockShared(&packet_lock);
    row_count = std::min(published_count, rows.size());
    std::copy_n(published_rows.begin(), row_count, rows.begin());
    map_name = published_map_name;
    ::ReleaseSRWLockShared(&packet_lock);
    current_page = 0;
    phase = failed ? browser_phase::failed : browser_phase::ready;
    (void)published_map_id;
    (void)render_browser();
}

bool handle_map_drop_browser_message(const MSG& message) noexcept {
    if (!feature_enabled(ipc::feature_id::minimap_layout)) {
        return false;
    }
    if ((message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN) &&
        message.wParam == VK_ESCAPE && visible) {
        return close_map_drop_browser();
    }
    if (message.message != WM_LBUTTONDOWN) {
        return false;
    }
    stock_widget_border label{};
    if (!map_name_bounds(label)) {
        return false;
    }
    const std::int32_t x = static_cast<std::int16_t>(LOWORD(message.lParam));
    const std::int32_t y = static_cast<std::int16_t>(HIWORD(message.lParam));
    if (x < label.left || x >= label.right || y < label.top || y >= label.bottom) {
        return false;
    }
    if (visible) {
        (void)close_map_drop_browser();
    } else {
        begin_loading();
    }
    return true;
}

bool close_map_drop_browser() noexcept {
    if (!visible) {
        return false;
    }
    visible = false;
    const std::uintptr_t window = nodes[0].object;
    if (window != 0) {
        (void)stock_widget_view(window).set_visible(false);
    }
    return true;
}

void shutdown_map_drop_browser() noexcept {
    visible = false;
    release_tnt_tree(nodes.data(), nodes.size(), root_lease);
    row_count = 0;
    map_name.fill('\0');
    phase = browser_phase::idle;
}

} // namespace arcane::agent
