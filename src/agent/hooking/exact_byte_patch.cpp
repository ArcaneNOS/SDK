#include "exact_byte_patch.hpp"

#include <Windows.h>

#include <array>
#include <cstring>

#include "thread_freezer.hpp"

namespace arcane::agent::hooking {
namespace {

constexpr std::size_t maximum_patch_group = 64;

[[nodiscard]] bool valid(const exact_byte_patch_spec& specification) noexcept {
    return specification.target != nullptr && specification.size != 0 &&
        specification.size <= specification.stock.size() &&
        specification.instruction_begin != nullptr &&
        specification.instruction_size >= specification.size;
}

[[nodiscard]] bool bytes_equal(
    const exact_byte_patch_spec& specification,
    const std::array<std::byte, 8>& expected) noexcept {
    __try {
        return std::memcmp(
            specification.target,
            expected.data(),
            specification.size) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool write_bytes(
    const exact_byte_patch_spec& specification,
    const std::array<std::byte, 8>& bytes) noexcept {
    DWORD old_protection = 0;
    if (::VirtualProtect(
            specification.target,
            specification.size,
            PAGE_EXECUTE_READWRITE,
            &old_protection) == FALSE) {
        return false;
    }
    __try {
        std::memcpy(specification.target, bytes.data(), specification.size);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        DWORD ignored = 0;
        (void)::VirtualProtect(
            specification.target,
            specification.size,
            old_protection,
            &ignored);
        return false;
    }
    const bool flushed = ::FlushInstructionCache(
        ::GetCurrentProcess(),
        specification.target,
        specification.size) != FALSE;
    DWORD ignored = 0;
    const bool restored = ::VirtualProtect(
        specification.target,
        specification.size,
        old_protection,
        &ignored) != FALSE;
    return flushed && restored;
}

} // namespace

bool update_exact_byte_patches(
    std::span<const exact_byte_patch_spec> specifications,
    bool enable) noexcept {
    if (specifications.empty() || specifications.size() > maximum_patch_group) {
        return false;
    }

    std::array<code_range, maximum_patch_group> ranges{};
    bool any_source = false;
    bool any_target = false;
    for (std::size_t index = 0; index < specifications.size(); ++index) {
        const exact_byte_patch_spec& specification = specifications[index];
        if (!valid(specification)) {
            return false;
        }
        ranges[index] = {specification.instruction_begin, specification.instruction_size};
        const auto& source = enable ? specification.stock : specification.patched;
        const auto& target = enable ? specification.patched : specification.stock;
        if (bytes_equal(specification, target)) {
            any_target = true;
            continue;
        }
        if (!bytes_equal(specification, source)) {
            return false;
        }
        any_source = true;
    }
    if (any_source && any_target) {
        return false;
    }
    if (any_target) {
        return true;
    }

    thread_freezer freezer;
    if (!freezer.acquire() || !freezer.instruction_pointers_outside(
            std::span<const code_range>(ranges.data(), specifications.size()))) {
        return false;
    }

    std::size_t written = 0;
    const auto rollback = [&]() noexcept {
        while (written != 0) {
            --written;
            const exact_byte_patch_spec& specification = specifications[written];
            const auto& bytes = enable ? specification.stock : specification.patched;
            (void)write_bytes(specification, bytes);
        }
    };

    for (const exact_byte_patch_spec& specification : specifications) {
        const auto& target = enable ? specification.patched : specification.stock;
        if (!write_bytes(specification, target)) {
            rollback();
            return false;
        }
        ++written;
    }
    return true;
}

} // namespace arcane::agent::hooking
