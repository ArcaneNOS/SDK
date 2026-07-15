#pragma once

#include <Windows.h>

namespace arcane::agent {

[[nodiscard]] bool install_ui_thread_dispatcher(HMODULE module) noexcept;
void wake_ui_thread_dispatcher() noexcept;
void uninstall_ui_thread_dispatcher() noexcept;

} // namespace arcane::agent
