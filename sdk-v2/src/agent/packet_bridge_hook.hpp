#pragma once

#include <cstdint>

namespace arcane::agent {

[[nodiscard]] bool install_packet_bridge_hooks() noexcept;
[[nodiscard]] std::uintptr_t installed_packet_send_target() noexcept;
[[nodiscard]] std::uintptr_t original_packet_send_target() noexcept;

} // namespace arcane::agent
