#include "thread_freezer.hpp"

#include <TlHelp32.h>

#include <cstdint>

#include <arcane/memory/unique_handle.hpp>

#include "../startup_diagnostics.hpp"

namespace arcane::agent::hooking {

thread_freezer::~thread_freezer() noexcept {
    resume_all();
}

bool thread_freezer::acquire() noexcept {
    memory::unique_handle snapshot(::CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0));
    if (!snapshot || snapshot.get() == INVALID_HANDLE_VALUE) {
        record_startup_stage("thread-freezer.snapshot", false, ::GetLastError());
        return false;
    }

    const DWORD process_id = ::GetCurrentProcessId();
    const DWORD current_thread_id = ::GetCurrentThreadId();
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    if (::Thread32First(snapshot.get(), &entry) == FALSE) {
        record_startup_stage("thread-freezer.first", false, ::GetLastError());
        return false;
    }

    do {
        if (entry.th32OwnerProcessID != process_id || entry.th32ThreadID == current_thread_id) {
            continue;
        }
        if (count_ == threads_.size()) {
            resume_all();
            record_startup_stage("thread-freezer.capacity", false, ERROR_BUFFER_OVERFLOW);
            return false;
        }

        HANDLE thread = ::OpenThread(
            THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | SYNCHRONIZE,
            FALSE,
            entry.th32ThreadID);
        if (thread == nullptr) {
            const DWORD error = ::GetLastError();
            // A thread may legitimately disappear between the Toolhelp snapshot and
            // OpenThread. Only that proven race is ignored; access failures for a
            // live thread remain fail-closed.
            if (error == ERROR_INVALID_PARAMETER || error == ERROR_NOT_FOUND) {
                continue;
            }
            resume_all();
            record_startup_stage("thread-freezer.open", false, error);
            return false;
        }
        if (::SuspendThread(thread) == static_cast<DWORD>(-1)) {
            const DWORD error = ::GetLastError();
            const DWORD wait = ::WaitForSingleObject(thread, 0);
            ::CloseHandle(thread);
            if (wait == WAIT_OBJECT_0 || error == ERROR_INVALID_PARAMETER ||
                error == ERROR_INVALID_HANDLE) {
                continue;
            }
            resume_all();
            record_startup_stage("thread-freezer.suspend", false, error);
            return false;
        }
        threads_[count_++] = thread;
    } while (::Thread32Next(snapshot.get(), &entry) != FALSE);
    const DWORD iteration_error = ::GetLastError();
    if (iteration_error != ERROR_NO_MORE_FILES) {
        resume_all();
        record_startup_stage("thread-freezer.next", false, iteration_error);
        return false;
    }
    return true;
}

bool thread_freezer::instruction_pointers_outside(
    std::span<const code_range> ranges) noexcept {
    for (std::size_t index = 0; index < count_; ++index) {
        CONTEXT context{};
        context.ContextFlags = CONTEXT_CONTROL;
        if (::GetThreadContext(threads_[index], &context) == FALSE) {
            const DWORD error = ::GetLastError();
            if (::WaitForSingleObject(threads_[index], 0) == WAIT_OBJECT_0) {
                continue;
            }
            resume_all();
            record_startup_stage("thread-freezer.context", false, error);
            return false;
        }
#if defined(_M_IX86)
        const std::uintptr_t instruction = static_cast<std::uintptr_t>(context.Eip);
#elif defined(_M_X64)
        const std::uintptr_t instruction = static_cast<std::uintptr_t>(context.Rip);
#else
#error Unsupported architecture
#endif
        for (const code_range& range : ranges) {
            const std::uintptr_t begin = reinterpret_cast<std::uintptr_t>(range.begin);
            if (range.begin == nullptr || range.size == 0 || begin + range.size < begin) {
                return false;
            }
            if (instruction >= begin && instruction < begin + range.size) {
                return false;
            }
        }
    }
    return true;
}

void thread_freezer::resume_all() noexcept {
    while (count_ != 0) {
        HANDLE thread = threads_[--count_];
        (void)::ResumeThread(thread);
        ::CloseHandle(thread);
        threads_[count_] = nullptr;
    }
}

} // namespace arcane::agent::hooking
