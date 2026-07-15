#include "relative_call.hpp"

#include <Windows.h>

#include <bit>
#include <cstring>
#include <limits>

#include "thread_freezer.hpp"

namespace arcane::agent::hooking {
namespace {

[[nodiscard]] bool executable_memory(const void* address, std::size_t size) noexcept {
    MEMORY_BASIC_INFORMATION information{};
    if (address == nullptr || size == 0 ||
        ::VirtualQuery(address, &information, sizeof(information)) != sizeof(information) ||
        information.State != MEM_COMMIT ||
        (information.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
        return false;
    }
    const DWORD protection = information.Protect & 0xFFU;
    const bool executable = protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ ||
        protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
    const std::uintptr_t begin = reinterpret_cast<std::uintptr_t>(address);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(information.BaseAddress) +
        information.RegionSize;
    return executable && end >= begin && size <= end - begin;
}

} // namespace

bool install_relative_call(
    const relative_call_spec& specification,
    std::uintptr_t& original_target) noexcept {
    original_target = 0;
    if (specification.target == nullptr || specification.hook == nullptr ||
        specification.expected[0] != std::byte{0xE8} ||
        !executable_memory(specification.target, specification.expected.size()) ||
        std::memcmp(
            specification.target,
            specification.expected.data(),
            specification.expected.size()) != 0) {
        return false;
    }

    std::int32_t original_displacement = 0;
    std::memcpy(&original_displacement, specification.target + 1, sizeof(original_displacement));
    const std::uintptr_t instruction =
        reinterpret_cast<std::uintptr_t>(specification.target);
    const std::uintptr_t original = static_cast<std::uintptr_t>(
        static_cast<std::intptr_t>(instruction + 5) + original_displacement);
    if (original == 0 ||
        (specification.expected_original != 0 && original != specification.expected_original)) {
        return false;
    }

    const std::intptr_t difference =
        reinterpret_cast<std::intptr_t>(specification.hook) -
        static_cast<std::intptr_t>(instruction + 5);
    if (difference < std::numeric_limits<std::int32_t>::min() ||
        difference > std::numeric_limits<std::int32_t>::max()) {
        return false;
    }
    const std::int32_t hook_displacement = static_cast<std::int32_t>(difference);
    std::array<std::byte, 5> replacement{};
    replacement[0] = std::byte{0xE8};
    std::memcpy(replacement.data() + 1, &hook_displacement, sizeof(hook_displacement));

    const code_range range{specification.target, specification.expected.size()};
    thread_freezer threads;
    if (!threads.acquire() || !threads.instruction_pointers_outside(
            std::span<const code_range>(&range, 1)) ||
        std::memcmp(
            specification.target,
            specification.expected.data(),
            specification.expected.size()) != 0) {
        return false;
    }

    DWORD previous = 0;
    if (::VirtualProtect(
            specification.target,
            specification.expected.size(),
            PAGE_EXECUTE_READWRITE,
            &previous) == FALSE) {
        return false;
    }
    std::memcpy(
        specification.target,
        replacement.data(),
        replacement.size());
    const bool flushed = ::FlushInstructionCache(
        ::GetCurrentProcess(), specification.target, replacement.size()) != FALSE;
    DWORD ignored = 0;
    const bool restored = ::VirtualProtect(
        specification.target,
        specification.expected.size(),
        previous,
        &ignored) != FALSE;
    if (!flushed || !restored) {
        DWORD rollback_protection = 0;
        if (::VirtualProtect(
                specification.target,
                specification.expected.size(),
                PAGE_EXECUTE_READWRITE,
                &rollback_protection) != FALSE) {
            std::memcpy(
                specification.target,
                specification.expected.data(),
                specification.expected.size());
            (void)::FlushInstructionCache(
                ::GetCurrentProcess(), specification.target, specification.expected.size());
            (void)::VirtualProtect(
                specification.target,
                specification.expected.size(),
                previous,
                &ignored);
        }
        return false;
    }

    original_target = original;
    return true;
}

} // namespace arcane::agent::hooking
