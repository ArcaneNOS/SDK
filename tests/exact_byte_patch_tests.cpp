#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstring>
#include <iostream>

#include "hooking/exact_byte_patch.hpp"

namespace {

using arcane::agent::hooking::exact_byte_patch_spec;

[[nodiscard]] exact_byte_patch_spec make_spec(
    std::byte* page,
    std::size_t offset,
    std::byte stock,
    std::byte patched) {
    exact_byte_patch_spec result{};
    result.target = page + offset;
    result.stock[0] = stock;
    result.patched[0] = patched;
    result.size = 1;
    result.instruction_begin = page + offset;
    result.instruction_size = 1;
    return result;
}

DWORD WINAPI transient_thread(void*) noexcept {
    return ERROR_SUCCESS;
}

DWORD WINAPI churn_threads(void* context) noexcept {
    const HANDLE stop_event = static_cast<HANDLE>(context);
    while (::WaitForSingleObject(stop_event, 0) == WAIT_TIMEOUT) {
        HANDLE thread = ::CreateThread(nullptr, 0, transient_thread, nullptr, 0, nullptr);
        if (thread != nullptr) {
            ::CloseHandle(thread);
        }
        ::Sleep(1);
    }
    return ERROR_SUCCESS;
}

} // namespace

int main() {
    auto* page = static_cast<std::byte*>(::VirtualAlloc(
        nullptr,
        4096,
        MEM_COMMIT | MEM_RESERVE,
        PAGE_READWRITE));
    if (page == nullptr) {
        return 1;
    }
    page[8] = std::byte{0x11};
    page[16] = std::byte{0x22};
    DWORD old_protection = 0;
    if (::VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old_protection) == FALSE) {
        ::VirtualFree(page, 0, MEM_RELEASE);
        return 1;
    }

    std::array specifications{
        make_spec(page, 8, std::byte{0x11}, std::byte{0xAA}),
        make_spec(page, 16, std::byte{0x22}, std::byte{0xBB}),
    };
    bool passed = arcane::agent::hooking::update_exact_byte_patches(specifications, true);
    passed = passed && page[8] == std::byte{0xAA} && page[16] == std::byte{0xBB};
    passed = passed && arcane::agent::hooking::update_exact_byte_patches(specifications, false);
    passed = passed && page[8] == std::byte{0x11} && page[16] == std::byte{0x22};

    DWORD writable_protection = 0;
    if (::VirtualProtect(page, 4096, PAGE_READWRITE, &writable_protection) != FALSE) {
        page[16] = std::byte{0x33};
        DWORD ignored = 0;
        (void)::VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &ignored);
    } else {
        passed = false;
    }
    passed = passed &&
        !arcane::agent::hooking::update_exact_byte_patches(specifications, true) &&
        page[8] == std::byte{0x11} && page[16] == std::byte{0x33};

    // Exercise the startup race that motivated the freezer hardening: a thread
    // can disappear after Toolhelp captured it but before OpenThread/SuspendThread.
    if (::VirtualProtect(page, 4096, PAGE_READWRITE, &writable_protection) != FALSE) {
        page[16] = std::byte{0x22};
        DWORD ignored = 0;
        (void)::VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &ignored);
    } else {
        passed = false;
    }
    HANDLE stop_event = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE churner = stop_event != nullptr
        ? ::CreateThread(nullptr, 0, churn_threads, stop_event, 0, nullptr)
        : nullptr;
    if (churner == nullptr) {
        passed = false;
    } else {
        for (std::size_t attempt = 0; attempt < 64 && passed; ++attempt) {
            passed = arcane::agent::hooking::update_exact_byte_patches(specifications, true) &&
                arcane::agent::hooking::update_exact_byte_patches(specifications, false);
        }
        (void)::SetEvent(stop_event);
        const DWORD wait = ::WaitForSingleObject(churner, 5'000);
        passed = passed && wait == WAIT_OBJECT_0;
        ::CloseHandle(churner);
    }
    if (stop_event != nullptr) {
        ::CloseHandle(stop_event);
    }

    ::VirtualFree(page, 0, MEM_RELEASE);
    if (!passed) {
        return 1;
    }
    std::cout << "FOCUSED_EXACT_PATCH=PASS\n";
    return 0;
}
