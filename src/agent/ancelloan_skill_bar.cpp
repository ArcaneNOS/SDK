#include "ancelloan_skill_bar.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <arcane/contracts/client_contract.generated.hpp>
#include <arcane/ipc/protocol.hpp>

#include "feature_gate.hpp"
#include "stock_widget_view.hpp"

namespace arcane::agent {
namespace {

constexpr std::size_t maximum_depth = 4U;
constexpr std::size_t maximum_visited = 128U;
constexpr std::size_t maximum_children = 512U;
constexpr std::size_t ancelloan_dereference_depth = 2U;
constexpr stock_widget_border hidden_border{-30'000, -30'000, -29'999, -29'999};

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

} // namespace

void sync_ancelloan_skill_bar() noexcept {
    if (!feature_enabled(ipc::feature_id::ancelloan_skill_bar)) {
        return;
    }
    const std::uintptr_t root = resolve_stock_widget(
        ancelloan_symbol.rva, ancelloan_dereference_depth);
    std::array<std::uintptr_t, maximum_visited> visited{};
    std::size_t visited_count = 0;
    hide_tree(root, 0, visited, visited_count);
}

} // namespace arcane::agent
