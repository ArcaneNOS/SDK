#pragma once

#include <Windows.h>

namespace arcane::diagnostics {

[[nodiscard]] bool initialize_crash_diagnostics(
    HMODULE module,
    const char* component,
    const char* expected_client_sha256) noexcept;

void prepare_crash_reporting_for_current_thread() noexcept;
void record_crash_breadcrumb(const char* value) noexcept;
void record_fatal_message(const char* reason) noexcept;

} // namespace arcane::diagnostics
