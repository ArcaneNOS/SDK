#pragma once

#include <cstddef>
#include <cstdint>

namespace arcane::agent::native_memory {

[[nodiscard]] bool has_access(
    std::uintptr_t address,
    std::size_t size,
    bool write,
    bool execute = false) noexcept;

[[nodiscard]] bool read_pointer(
    std::uintptr_t address,
    std::uintptr_t& value) noexcept;

} // namespace arcane::agent::native_memory
