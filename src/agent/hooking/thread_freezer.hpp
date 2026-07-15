#pragma once

#include <Windows.h>

#include <array>
#include <cstddef>
#include <span>

namespace arcane::agent::hooking {

struct code_range final {
    const std::byte* begin = nullptr;
    std::size_t size = 0;
};

class thread_freezer final {
public:
    thread_freezer() noexcept = default;
    thread_freezer(const thread_freezer&) = delete;
    thread_freezer& operator=(const thread_freezer&) = delete;
    ~thread_freezer() noexcept;

    [[nodiscard]] bool acquire() noexcept;
    [[nodiscard]] bool instruction_pointers_outside(
        std::span<const code_range> ranges) noexcept;

private:
    void resume_all() noexcept;

    static constexpr std::size_t maximum_threads = 256;
    std::array<HANDLE, maximum_threads> threads_{};
    std::size_t count_ = 0;
};

} // namespace arcane::agent::hooking
