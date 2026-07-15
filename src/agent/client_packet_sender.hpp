#pragma once

#include <cstddef>

namespace arcane::agent {

[[nodiscard]] bool send_client_packet(const char* packet, std::size_t size) noexcept;

} // namespace arcane::agent
