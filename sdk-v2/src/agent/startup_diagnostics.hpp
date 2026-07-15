#pragma once

#include <Windows.h>

namespace arcane::agent {

void initialize_startup_diagnostics(HMODULE module) noexcept;
void record_startup_stage(const char* stage, bool success, DWORD error) noexcept;

} // namespace arcane::agent
