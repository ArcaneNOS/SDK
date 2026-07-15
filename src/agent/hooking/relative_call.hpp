#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::agent::hooking {

struct relative_call_spec final {
    std::byte* target = nullptr;
    const void* hook = nullptr;
    std::uintptr_t expected_original = 0;
    std::array<std::byte, 5> expected{};
};

[[nodiscard]] bool install_relative_call(
    const relative_call_spec& specification,
    std::uintptr_t& original_target) noexcept;

} // namespace arcane::agent::hooking
