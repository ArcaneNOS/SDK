#pragma once

namespace arcane::agent {

// Installs the two version-locked NoS0577 send-call wrappers. The patch changes only
// each aligned rel32 operand while retaining the existing E8 opcode, so callers never
// observe a partially written instruction.
[[nodiscard]] bool install_login_authorization_hook() noexcept;

} // namespace arcane::agent
