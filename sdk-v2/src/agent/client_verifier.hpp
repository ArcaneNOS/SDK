#pragma once

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::agent {

struct client_verification final {
    bool valid = false;
    DWORD error = ERROR_SUCCESS;
    std::array<std::byte, 32> sha256{};
};

[[nodiscard]] client_verification verify_current_client() noexcept;

} // namespace arcane::agent
