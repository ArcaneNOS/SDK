#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace arcane::agent {

struct stock_widget_border final {
    std::int16_t left = 0;
    std::int16_t top = 0;
    std::int16_t right = 0;
    std::int16_t bottom = 0;

    [[nodiscard]] std::int32_t width() const noexcept { return right - left; }
    [[nodiscard]] std::int32_t height() const noexcept { return bottom - top; }
};

// Non-owning guarded view over one live stock TNT/TLBS widget. It never retains
// child pointers beyond the caller's current UI-thread operation.
class stock_widget_view final {
public:
    explicit stock_widget_view(std::uintptr_t address = 0) noexcept : address_(address) {}

    [[nodiscard]] std::uintptr_t address() const noexcept { return address_; }
    [[nodiscard]] bool live(bool writable = false) const noexcept;
    [[nodiscard]] bool parent(std::uintptr_t& output) const noexcept;
    [[nodiscard]] bool border(stock_widget_border& output) const noexcept;
    [[nodiscard]] bool visible(bool& output) const noexcept;
    [[nodiscard]] bool handling_click(bool& output) const noexcept;
    [[nodiscard]] bool children(
        std::span<std::uintptr_t> output,
        std::size_t& count) const noexcept;
    [[nodiscard]] bool reparent_to(
        std::uintptr_t new_parent,
        std::uintptr_t fallback_old_parent = 0) const noexcept;
    [[nodiscard]] bool set_border(const stock_widget_border& value) const noexcept;
    [[nodiscard]] bool set_visible(bool visible) const noexcept;
    [[nodiscard]] bool set_handling_click(bool enabled) const noexcept;

private:
    std::uintptr_t address_ = 0;
};

// Resolves an exact-client data symbol relative to Arcane.exe and follows a
// bounded pointer chain. Returns zero for null, inaccessible, or cyclic chains.
[[nodiscard]] std::uintptr_t resolve_stock_widget(
    std::uint32_t rva,
    std::size_t dereference_depth) noexcept;

} // namespace arcane::agent
