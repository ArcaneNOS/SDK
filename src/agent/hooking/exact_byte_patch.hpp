#pragma once

#include <array>
#include <cstddef>
#include <span>

namespace arcane::agent::hooking {

struct exact_byte_patch_spec final {
    std::byte* target = nullptr;
    std::array<std::byte, 8> stock{};
    std::array<std::byte, 8> patched{};
    std::size_t size = 0;
    const std::byte* instruction_begin = nullptr;
    std::size_t instruction_size = 0;
};

// Applies or restores a complete group. Every member is verified before the
// first write, other threads are held outside the affected instructions, and a
// failed write rolls earlier members back to their original side.
[[nodiscard]] bool update_exact_byte_patches(
    std::span<const exact_byte_patch_spec> specifications,
    bool enable) noexcept;

} // namespace arcane::agent::hooking
