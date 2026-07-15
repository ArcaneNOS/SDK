#pragma once

namespace arcane::agent {

// Called only by the stock UI-thread dispatcher.
void sync_standard_info_ui() noexcept;

// Called while the dispatcher is not installed (startup or shutdown).
void reset_standard_info() noexcept;

} // namespace arcane::agent
