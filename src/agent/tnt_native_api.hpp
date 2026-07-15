#pragma once

#include <cstddef>
#include <cstdint>

#include <arcane/ui/components.hpp>

namespace arcane::agent::tnt_native {

[[nodiscard]] bool verify_contract(std::uintptr_t module_base) noexcept;
[[nodiscard]] bool live_object(
    std::uintptr_t object,
    std::size_t required_size,
    bool writable) noexcept;
[[nodiscard]] bool read_bounds(std::uintptr_t object, ui::bounds& output) noexcept;
[[nodiscard]] bool set_bounds(
    std::uintptr_t module_base,
    std::uintptr_t object,
    const ui::bounds& value) noexcept;

} // namespace arcane::agent::tnt_native
