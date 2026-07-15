#include "inline_detour.hpp"

#include <Windows.h>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>

#include "thread_freezer.hpp"

namespace arcane::agent::hooking {
namespace {

constexpr std::size_t maximum_transaction_detours = 32;

[[nodiscard]] bool executable_memory(const void* address, std::size_t size) noexcept {
    MEMORY_BASIC_INFORMATION information{};
    if (::VirtualQuery(address, &information, sizeof(information)) != sizeof(information) ||
        information.State != MEM_COMMIT || (information.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
        return false;
    }
    const DWORD protection = information.Protect & 0xFFU;
    const bool executable = protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ ||
        protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
    const std::uintptr_t begin = reinterpret_cast<std::uintptr_t>(address);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(information.BaseAddress) +
        information.RegionSize;
    return executable && size <= end - begin;
}

[[nodiscard]] std::int32_t relative_displacement(
    std::uintptr_t instruction,
    std::uintptr_t destination) noexcept {
    const std::uint32_t bits = static_cast<std::uint32_t>(destination - (instruction + 5));
    return std::bit_cast<std::int32_t>(bits);
}

void release_trampolines(
    std::span<const inline_detour_spec> specifications,
    std::span<installed_inline_detour> installed) noexcept {
    for (std::size_t index = 0; index < installed.size(); ++index) {
        installed_inline_detour& detour = installed[index];
        if (specifications[index].trampoline_slot != nullptr) {
            *specifications[index].trampoline_slot = 0;
        }
        if (detour.trampoline != nullptr) {
            ::VirtualFree(detour.trampoline, 0, MEM_RELEASE);
            detour.trampoline = nullptr;
        }
    }
}

[[nodiscard]] bool prepare_trampolines(
    std::span<const inline_detour_spec> specifications,
    std::span<installed_inline_detour> installed) noexcept {
    for (std::size_t index = 0; index < specifications.size(); ++index) {
        const inline_detour_spec& specification = specifications[index];
        if (specification.trampoline_slot == nullptr) {
            continue;
        }
        const std::size_t trampoline_size = specification.overwrite_size + 5;
        auto* trampoline = static_cast<std::byte*>(::VirtualAlloc(
            nullptr, trampoline_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        if (trampoline == nullptr) {
            return false;
        }
        installed[index].trampoline = trampoline;
        *specification.trampoline_slot = reinterpret_cast<std::uintptr_t>(trampoline);
        std::memcpy(trampoline, specification.expected.data(), specification.overwrite_size);
        trampoline[specification.overwrite_size] = std::byte{0xE9};
        const std::int32_t back = relative_displacement(
            reinterpret_cast<std::uintptr_t>(trampoline + specification.overwrite_size),
            reinterpret_cast<std::uintptr_t>(specification.target + specification.overwrite_size));
        std::memcpy(trampoline + specification.overwrite_size + 1, &back, sizeof(back));

        DWORD previous = 0;
        if (::VirtualProtect(trampoline, trampoline_size, PAGE_EXECUTE_READ, &previous) == FALSE ||
            ::FlushInstructionCache(::GetCurrentProcess(), trampoline, trampoline_size) == FALSE) {
            return false;
        }
    }
    return true;
}

} // namespace

bool install_inline_detours(
    std::span<const inline_detour_spec> specifications,
    std::span<installed_inline_detour> installed) noexcept {
    if (specifications.empty() || specifications.size() != installed.size() ||
        specifications.size() > maximum_transaction_detours) {
        return false;
    }
    for (installed_inline_detour& detour : installed) {
        detour = {};
    }
    for (const inline_detour_spec& specification : specifications) {
        if (specification.target == nullptr || specification.hook == nullptr ||
            specification.overwrite_size < 5 ||
            specification.overwrite_size > maximum_detour_overwrite ||
            !executable_memory(specification.target, specification.overwrite_size) ||
            std::memcmp(
                specification.target,
                specification.expected.data(),
                specification.overwrite_size) != 0) {
            return false;
        }
    }
    if (!prepare_trampolines(specifications, installed)) {
        release_trampolines(specifications, installed);
        return false;
    }

    std::array<code_range, maximum_transaction_detours> ranges{};
    for (std::size_t index = 0; index < specifications.size(); ++index) {
        ranges[index] = code_range{
            specifications[index].target,
            specifications[index].overwrite_size};
    }
    thread_freezer threads;
    if (!threads.acquire() || !threads.instruction_pointers_outside(
            std::span<const code_range>(ranges.data(), specifications.size()))) {
        release_trampolines(specifications, installed);
        return false;
    }
    for (const inline_detour_spec& specification : specifications) {
        if (std::memcmp(
                specification.target,
                specification.expected.data(),
                specification.overwrite_size) != 0) {
            release_trampolines(specifications, installed);
            return false;
        }
    }

    std::array<DWORD, maximum_transaction_detours> previous_protections{};
    std::size_t writable_count = 0;
    for (; writable_count < specifications.size(); ++writable_count) {
        const inline_detour_spec& specification = specifications[writable_count];
        if (::VirtualProtect(
                specification.target,
                specification.overwrite_size,
                PAGE_EXECUTE_READWRITE,
                &previous_protections[writable_count]) == FALSE) {
            break;
        }
    }
    if (writable_count != specifications.size()) {
        while (writable_count != 0) {
            --writable_count;
            DWORD ignored = 0;
            ::VirtualProtect(
                specifications[writable_count].target,
                specifications[writable_count].overwrite_size,
                previous_protections[writable_count],
                &ignored);
        }
        release_trampolines(specifications, installed);
        return false;
    }

    bool success = true;
    for (const inline_detour_spec& specification : specifications) {
        std::array<std::byte, maximum_detour_overwrite> patch{};
        std::fill(patch.begin(), patch.begin() + specification.overwrite_size, std::byte{0x90});
        patch[0] = std::byte{0xE9};
        const std::int32_t displacement = relative_displacement(
            reinterpret_cast<std::uintptr_t>(specification.target),
            reinterpret_cast<std::uintptr_t>(specification.hook));
        std::memcpy(patch.data() + 1, &displacement, sizeof(displacement));
        std::memcpy(specification.target, patch.data(), specification.overwrite_size);
        if (::FlushInstructionCache(
                ::GetCurrentProcess(), specification.target, specification.overwrite_size) == FALSE) {
            success = false;
            break;
        }
    }

    const bool patches_installed = success;
    if (!patches_installed) {
        for (const inline_detour_spec& specification : specifications) {
            std::memcpy(
                specification.target,
                specification.expected.data(),
                specification.overwrite_size);
            ::FlushInstructionCache(
                ::GetCurrentProcess(), specification.target, specification.overwrite_size);
        }
    }
    for (std::size_t index = 0; index < specifications.size(); ++index) {
        DWORD ignored = 0;
        const BOOL restored = ::VirtualProtect(
                specifications[index].target,
                specifications[index].overwrite_size,
                previous_protections[index],
                &ignored);
        if (restored == FALSE && patches_installed) {
            // The detour is already live. Retain its trampoline rather than creating a
            // dangling jump; make one best-effort retry to restore the original protection.
            ::VirtualProtect(
                specifications[index].target,
                specifications[index].overwrite_size,
                previous_protections[index],
                &ignored);
        }
    }
    if (!patches_installed) {
        release_trampolines(specifications, installed);
    }
    return patches_installed;
}

} // namespace arcane::agent::hooking
