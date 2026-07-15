#pragma once

namespace arcane::agent::transport {

[[nodiscard]] bool install_transport_crypto_hooks() noexcept;
void reset_transport_crypto_sessions() noexcept;

} // namespace arcane::agent::transport
