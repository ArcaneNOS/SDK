#pragma once

#include <Windows.h>

#include <array>
#include <cstddef>
#include <span>

namespace arcane::memory {

template <std::size_t Size>
class secure_buffer final {
public:
    secure_buffer() noexcept = default;
    secure_buffer(const secure_buffer&) = delete;
    secure_buffer& operator=(const secure_buffer&) = delete;
    secure_buffer(secure_buffer&&) = delete;
    secure_buffer& operator=(secure_buffer&&) = delete;

    ~secure_buffer() noexcept { ::SecureZeroMemory(bytes_.data(), bytes_.size()); }

    [[nodiscard]] std::span<std::byte, Size> bytes() noexcept { return bytes_; }
    [[nodiscard]] std::span<const std::byte, Size> bytes() const noexcept { return bytes_; }

private:
    std::array<std::byte, Size> bytes_{};
};

} // namespace arcane::memory
