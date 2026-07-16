#pragma once

#include <cstddef>
#include <cstdint>

namespace arcane::agent {

[[nodiscard]] bool configure_tnt_item_slot(
    std::uintptr_t base,
    std::uintptr_t widget,
    std::uint32_t item_vnum,
    std::uint32_t amount) noexcept;

[[nodiscard]] bool resolve_tnt_item_name_from_data(
    std::uintptr_t item_data,
    char* output,
    std::size_t output_capacity) noexcept;

[[nodiscard]] bool resolve_tnt_item_name(
    std::uintptr_t base,
    std::uint32_t item_vnum,
    char* output,
    std::size_t output_capacity) noexcept;

[[nodiscard]] bool configure_tnt_buff_slot(
    std::uintptr_t base,
    std::uintptr_t widget,
    std::uint32_t buff_card_id) noexcept;

[[nodiscard]] bool dispatch_tnt_buff_slot_right_mouse(
    std::uintptr_t widget,
    bool pressed) noexcept;

} // namespace arcane::agent
