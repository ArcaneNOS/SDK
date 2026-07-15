#include "ancelloan_skill_bar.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include <arcane/contracts/client_contract.generated.hpp>
#include <arcane/ipc/protocol.hpp>

#include "feature_gate.hpp"
#include "stock_widget_view.hpp"
#include "ui_thread_dispatcher.hpp"

namespace arcane::agent {
namespace {

constexpr std::size_t maximum_depth = 4U;
constexpr std::size_t maximum_visited = 128U;
constexpr std::size_t maximum_children = 512U;
constexpr std::size_t ancelloan_dereference_depth = 2U;
constexpr ULONGLONG settle_poll_interval_ms = 250U;
constexpr ULONGLONG settle_window_ms = 750U;
constexpr stock_widget_border hidden_border{-30'000, -30'000, -29'999, -29'999};

alignas(8) volatile LONG64 settle_until_ms = 0;
alignas(8) volatile LONG64 last_sync_ms = 0;
alignas(4) volatile LONG feature_was_enabled = 0;

constexpr contracts::symbol_contract ancelloan_symbol = []() constexpr {
    for (const contracts::symbol_contract& symbol : contracts::symbols) {
        if (symbol.name == "AncelloanSkillBarWidget") {
            return symbol;
        }
    }
    return contracts::symbol_contract{};
}();

static_assert(ancelloan_symbol.rva == 0x0038D11CU);

[[nodiscard]] bool already_visited(
    std::span<const std::uintptr_t> visited,
    std::uintptr_t widget) noexcept {
    for (const std::uintptr_t value : visited) {
        if (value == widget) {
            return true;
        }
    }
    return false;
}

void hide_tree(
    std::uintptr_t widget,
    std::size_t depth,
    std::array<std::uintptr_t, maximum_visited>& visited,
    std::size_t& visited_count) noexcept {
    if (widget == 0 || visited_count >= visited.size() ||
        already_visited(std::span(visited.data(), visited_count), widget)) {
        return;
    }
    stock_widget_view view(widget);
    stock_widget_border current{};
    if (!view.live(true) || !view.border(current)) {
        return;
    }
    visited[visited_count++] = widget;
    (void)view.set_visible(false);
    (void)view.set_handling_click(false);
    (void)view.set_border(hidden_border);
    if (depth >= maximum_depth) {
        return;
    }

    std::array<std::uintptr_t, maximum_children> children{};
    std::size_t child_count = 0;
    if (!view.children(children, child_count)) {
        return;
    }
    for (std::size_t index = 0; index < child_count; ++index) {
        const std::uintptr_t child = children[index];
        std::uintptr_t parent = 0;
        if (child == 0 || !stock_widget_view(child).parent(parent) || parent != widget) {
            continue;
        }
        hide_tree(child, depth + 1U, visited, visited_count);
    }
}

[[nodiscard]] std::string_view packet_header(std::string_view packet) noexcept {
    const std::size_t first = packet.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = packet.find_first_of(" \t\r\n", first);
    return packet.substr(
        first,
        last == std::string_view::npos ? packet.size() - first : last - first);
}

void request_settle_sync() noexcept {
    if (!feature_enabled(ipc::feature_id::ancelloan_skill_bar)) {
        return;
    }

    const LONG64 now = static_cast<LONG64>(::GetTickCount64());
    const LONG64 deadline = now + static_cast<LONG64>(settle_window_ms);
    LONG64 observed = ::InterlockedCompareExchange64(&settle_until_ms, 0, 0);
    const bool starting_window = observed <= now;
    while (observed < deadline) {
        const LONG64 previous = ::InterlockedCompareExchange64(
            &settle_until_ms, deadline, observed);
        if (previous == observed) {
            break;
        }
        observed = previous;
    }
    if (starting_window) {
        ::InterlockedExchange64(&last_sync_ms, 0);
    }
    wake_ui_thread_dispatcher();
}

} // namespace

void observe_ancelloan_skill_bar_packet(std::string_view packet) noexcept {
    const std::string_view header = packet_header(packet);
    if (header == "pski" || header == "dpski" || header == "petski" ||
        header == "sc_p" || header == "sc_n" || header == "sc_p_cts" ||
        header == "sc_p_stc" || header == "at" || header == "c_map" ||
        header == "mapclear") {
        request_settle_sync();
    }
}

void sync_ancelloan_skill_bar() noexcept {
    if (!feature_enabled(ipc::feature_id::ancelloan_skill_bar)) {
        if (::InterlockedExchange(&feature_was_enabled, 0) != 0) {
            ::InterlockedExchange64(&settle_until_ms, 0);
            ::InterlockedExchange64(&last_sync_ms, 0);
        }
        return;
    }
    if (::InterlockedCompareExchange(&feature_was_enabled, 1, 1) == 0 &&
        ::InterlockedCompareExchange(&feature_was_enabled, 1, 0) == 0) {
        request_settle_sync();
    }

    const LONG64 deadline = ::InterlockedCompareExchange64(&settle_until_ms, 0, 0);
    if (deadline == 0) {
        return;
    }
    const LONG64 now = static_cast<LONG64>(::GetTickCount64());
    if (now > deadline) {
        (void)::InterlockedCompareExchange64(&settle_until_ms, 0, deadline);
        return;
    }
    const LONG64 last = ::InterlockedCompareExchange64(&last_sync_ms, 0, 0);
    if (last != 0 && now - last < static_cast<LONG64>(settle_poll_interval_ms)) {
        return;
    }
    ::InterlockedExchange64(&last_sync_ms, now);

    const std::uintptr_t root = resolve_stock_widget(
        ancelloan_symbol.rva, ancelloan_dereference_depth);
    std::array<std::uintptr_t, maximum_visited> visited{};
    std::size_t visited_count = 0;
    hide_tree(root, 0, visited, visited_count);
}

} // namespace arcane::agent
