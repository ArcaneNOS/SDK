#pragma once

#include <cstddef>
#include <cstdint>

#include <arcane/ipc/protocol.hpp>
#include <arcane/ui/wire.hpp>

namespace arcane::agent {

using native_local_action_handler = void (*)(
    std::uint32_t action,
    std::uint32_t argument) noexcept;

struct native_action_context final {
    std::uint32_t magic = 0;
    ipc::feature_id feature{};
    std::uint16_t reserved = 0;
    std::uint32_t action = 0;
    std::uint32_t argument = 0;
    native_local_action_handler local_handler = nullptr;
};

struct native_widget_node final {
    std::uintptr_t object = 0;
    std::uintptr_t parent = 0;
    ui::widget_id id{};
    ui::widget_kind kind{};
    std::uint16_t reserved = 0;
    std::uint64_t content_signature = 0;
    ui::bounds configured_bounds{};
    bool bounds_initialized = false;
    native_action_context action{};
};

[[nodiscard]] bool commit_tnt_tree(
    ipc::feature_id feature,
    const ui::wire::widget_record* records,
    std::size_t count,
    native_widget_node* nodes,
    std::size_t capacity,
    std::uintptr_t& root_lease,
    native_local_action_handler local_handler = nullptr) noexcept;

// Renders the same reusable TNT record tree under a verified stock widget.
// This is used for embedded SDK controls without giving the host process a
// pointer to the client's Delphi object graph.
[[nodiscard]] bool commit_tnt_tree_under(
    ipc::feature_id feature,
    std::uintptr_t stock_parent,
    const ui::wire::widget_record* records,
    std::size_t count,
    native_widget_node* nodes,
    std::size_t capacity,
    std::uintptr_t& parent_lease,
    native_local_action_handler local_handler = nullptr) noexcept;

// Stock Delphi parents retain ownership of constructed children. Releasing an
// SDK lease therefore hides still-live widgets and clears only our non-owning
// handles; it never frees a client-owned object.
void release_tnt_tree(
    native_widget_node* nodes,
    std::size_t capacity,
    std::uintptr_t& root_lease) noexcept;

// True when the node still addresses the object it was constructed for: the exact
// Delphi class pointer, and the parent it was built under.
//
// Anything that keeps a node between commits needs this before touching it. The
// client rebuilds its HUD on every relog and character switch, and the widgets it
// destroys leave their memory committed, writable and still carrying a class
// pointer - so the page-level checks wave the corpse through, and the next write
// lands in whatever has since taken the block. This is the check the backend
// applies to its own nodes; callers that hold one across a frame need it too.
[[nodiscard]] bool node_still_live(const native_widget_node& node) noexcept;

} // namespace arcane::agent
