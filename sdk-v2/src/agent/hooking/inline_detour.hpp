#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace arcane::agent::hooking {

inline constexpr std::size_t maximum_detour_overwrite = 32;

struct inline_detour_spec final {
    std::byte* target = nullptr;
    const void* hook = nullptr;
    std::uintptr_t* trampoline_slot = nullptr;
    std::array<std::byte, maximum_detour_overwrite> expected{};
    std::size_t overwrite_size = 0;
};

struct installed_inline_detour final {
    void* trampoline = nullptr;
};

// Installs all supplied detours as one transaction while every other process thread is
// suspended outside the target ranges. Trampolines become RX before any target is changed.
[[nodiscard]] bool install_inline_detours(
    std::span<const inline_detour_spec> specifications,
    std::span<installed_inline_detour> installed) noexcept;

} // namespace arcane::agent::hooking
