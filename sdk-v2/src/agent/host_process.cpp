#include "host_process.hpp"

#include <bcrypt.h>

#include <array>
#include <cstddef>
#include <cwchar>

namespace arcane::agent {
namespace {

bool module_directory(HMODULE module, std::array<wchar_t, MAX_PATH>& directory) noexcept {
    const DWORD length = ::GetModuleFileNameW(module, directory.data(), static_cast<DWORD>(directory.size()));
    if (length == 0 || length >= directory.size()) {
        return false;
    }
    wchar_t* separator = std::wcsrchr(directory.data(), L'\\');
    if (separator == nullptr) {
        return false;
    }
    *(separator + 1) = L'\0';
    return true;
}

void nonce_hex(const std::array<std::byte, 32>& nonce, std::array<wchar_t, 65>& output) noexcept {
    constexpr wchar_t alphabet[] = L"0123456789ABCDEF";
    for (std::size_t index = 0; index < nonce.size(); ++index) {
        const auto value = static_cast<unsigned char>(nonce[index]);
        output[index * 2] = alphabet[value >> 4];
        output[index * 2 + 1] = alphabet[value & 0x0F];
    }
    output.back() = L'\0';
}

} // namespace

bool launch_host(HMODULE agent_module, host_session& session) noexcept {
    session = {};
    if (::BCryptGenRandom(
            nullptr,
            reinterpret_cast<PUCHAR>(session.nonce.data()),
            static_cast<ULONG>(session.nonce.size()),
            BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
        return false;
    }

    std::array<wchar_t, MAX_PATH> directory{};
    if (!module_directory(agent_module, directory)) {
        return false;
    }

    std::array<wchar_t, MAX_PATH> host_path = directory;
    if (std::wcslen(host_path.data()) + std::wcslen(L"arcane-sdk-host.exe") + 1 > host_path.size()) {
        return false;
    }
    ::wcscat_s(host_path.data(), host_path.size(), L"arcane-sdk-host.exe");

    std::array<wchar_t, MAX_PATH> config_path = directory;
    if (std::wcslen(config_path.data()) + std::wcslen(L"arcane-sdk.toml") + 1 >
        config_path.size()) {
        return false;
    }
    ::wcscat_s(config_path.data(), config_path.size(), L"arcane-sdk.toml");

    std::array<wchar_t, 65> nonce_text{};
    nonce_hex(session.nonce, nonce_text);
    const DWORD game_pid = ::GetCurrentProcessId();
    if (swprintf_s(
            session.pipe_name.data(), session.pipe_name.size(),
            L"\\\\.\\pipe\\arcane-sdk-v2-%lu-%.16ls", game_pid, nonce_text.data()) < 0) {
        return false;
    }

    std::array<wchar_t, 1024> command_line{};
    if (swprintf_s(
            command_line.data(), command_line.size(),
            L"\"%ls\" --pipe=\"%ls\" --session=%ls --game-pid=%lu --config=\"%ls\"",
            host_path.data(), session.pipe_name.data(), nonce_text.data(), game_pid,
            config_path.data()) < 0) {
        return false;
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    session.job.reset(::CreateJobObjectW(nullptr, nullptr));
    if (!session.job) {
        return false;
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION job_limits{};
    job_limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (::SetInformationJobObject(
            session.job.get(),
            JobObjectExtendedLimitInformation,
            &job_limits,
            sizeof(job_limits)) == FALSE) {
        session.job.reset();
        return false;
    }
    if (::CreateProcessW(
            host_path.data(), command_line.data(), nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED,
            nullptr, directory.data(),
            &startup, &process) == FALSE) {
        session.job.reset();
        return false;
    }
    if (::AssignProcessToJobObject(session.job.get(), process.hProcess) == FALSE ||
        ::ResumeThread(process.hThread) == static_cast<DWORD>(-1)) {
        (void)::TerminateProcess(process.hProcess, ERROR_PROCESS_ABORTED);
        ::CloseHandle(process.hThread);
        ::CloseHandle(process.hProcess);
        session.job.reset();
        return false;
    }
    ::CloseHandle(process.hThread);
    session.process.reset(process.hProcess);
    return true;
}

} // namespace arcane::agent
