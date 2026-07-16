#include <Windows.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <arcane/diagnostics/crash_diagnostics.hpp>

namespace {

[[nodiscard]] std::filesystem::path executable_directory() {
    std::wstring path(MAX_PATH, L'\0');
    const DWORD length = ::GetModuleFileNameW(
        nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size()) {
        return {};
    }
    path.resize(length);
    return std::filesystem::path(path).parent_path();
}

void remove_previous_reports(const std::filesystem::path& directory) {
    std::error_code error;
    std::filesystem::remove(directory / L"arcane-sdk-crash.log", error);
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        const std::wstring name = entry.path().filename().wstring();
        if (name.starts_with(L"arcane-sdk-crash-") &&
            entry.path().extension() == L".dmp") {
            std::filesystem::remove(entry.path(), error);
        }
    }
}

} // namespace

int wmain() {
    const std::filesystem::path directory = executable_directory();
    if (directory.empty()) {
        return 1;
    }
    remove_previous_reports(directory);

    if (!arcane::diagnostics::initialize_crash_diagnostics(
            ::GetModuleHandleW(nullptr),
            "focused-test",
            "test-client-sha256")) {
        return 2;
    }
    arcane::diagnostics::record_crash_breadcrumb("focused-test.breadcrumb");
    arcane::diagnostics::record_fatal_message("focused crash reporter test");

    const std::filesystem::path log_path = directory / L"arcane-sdk-crash.log";
    std::ifstream log(log_path, std::ios::binary);
    if (!log) {
        return 3;
    }
    const std::string text{
        std::istreambuf_iterator<char>(log), std::istreambuf_iterator<char>()};
    const auto contains = [&text](const char* value) {
        return text.find(value) != std::string::npos;
    };
    if (!contains("component=focused-test") ||
        !contains("expected_client_sha256=test-client-sha256") ||
        !contains("breadcrumb=focused-test.breadcrumb") ||
        !contains("reason=focused crash reporter test") ||
        !contains("minidump=") ||
        !contains("status=written")) {
        return 4;
    }

    bool dump_found = false;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        const std::wstring name = entry.path().filename().wstring();
        if (!name.starts_with(L"arcane-sdk-crash-") ||
            entry.path().extension() != L".dmp") {
            continue;
        }
        dump_found = entry.file_size() > 0;
        std::filesystem::remove(entry.path(), error);
    }
    log.close();
    std::filesystem::remove(log_path, error);
    return dump_found ? 0 : 5;
}
