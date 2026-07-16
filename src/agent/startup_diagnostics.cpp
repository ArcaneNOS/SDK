#include "startup_diagnostics.hpp"

#include <array>
#include <cstdio>
#include <cwchar>

#include <arcane/diagnostics/crash_diagnostics.hpp>

namespace arcane::agent {
namespace {

alignas(4) volatile LONG initialized = 0;
std::array<wchar_t, MAX_PATH> diagnostic_path{};

[[nodiscard]] bool build_diagnostic_path(HMODULE module) noexcept {
    const DWORD length = ::GetModuleFileNameW(
        module, diagnostic_path.data(), static_cast<DWORD>(diagnostic_path.size()));
    if (length == 0 || length >= diagnostic_path.size()) {
        return false;
    }
    wchar_t* separator = std::wcsrchr(diagnostic_path.data(), L'\\');
    if (separator == nullptr) {
        return false;
    }
    constexpr wchar_t filename[] = L"arcane-sdk-startup.log";
    constexpr std::size_t filename_size = sizeof(filename) / sizeof(filename[0]);
    const std::size_t prefix = static_cast<std::size_t>(separator + 1 - diagnostic_path.data());
    if (prefix + filename_size > diagnostic_path.size()) {
        return false;
    }
    std::wmemcpy(diagnostic_path.data() + prefix, filename, filename_size);
    return true;
}

} // namespace

void initialize_startup_diagnostics(HMODULE module) noexcept {
    if (::InterlockedCompareExchange(&initialized, 1, 0) != 0) {
        return;
    }
    if (module == nullptr || !build_diagnostic_path(module)) {
        diagnostic_path[0] = L'\0';
        return;
    }
    HANDLE file = ::CreateFileW(
        diagnostic_path.data(), GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        ::CloseHandle(file);
    }
}

void record_startup_stage(const char* stage, bool success, DWORD error) noexcept {
    diagnostics::record_crash_breadcrumb(stage);
    if (diagnostic_path[0] == L'\0' || stage == nullptr) {
        return;
    }
    HANDLE file = ::CreateFileW(
        diagnostic_path.data(), FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }

    SYSTEMTIME now{};
    ::GetSystemTime(&now);
    std::array<char, 256> line{};
    const int formatted = std::snprintf(
        line.data(), line.size(),
        "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ pid=%lu tid=%lu stage=%s status=%s error=%lu\r\n",
        static_cast<unsigned>(now.wYear), static_cast<unsigned>(now.wMonth),
        static_cast<unsigned>(now.wDay), static_cast<unsigned>(now.wHour),
        static_cast<unsigned>(now.wMinute), static_cast<unsigned>(now.wSecond),
        static_cast<unsigned>(now.wMilliseconds), ::GetCurrentProcessId(),
        ::GetCurrentThreadId(), stage, success ? "ok" : "failed", error);
    if (formatted > 0) {
        const DWORD size = static_cast<DWORD>(
            formatted < static_cast<int>(line.size()) ? formatted : line.size() - 1);
        DWORD written = 0;
        (void)::WriteFile(file, line.data(), size, &written, nullptr);
    }
    ::CloseHandle(file);
}

} // namespace arcane::agent
