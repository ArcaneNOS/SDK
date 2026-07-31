#include "native_memory.hpp"

#include <Windows.h>

#include <algorithm>

namespace arcane::agent::native_memory {
namespace {

struct client_image_range final {
    std::uintptr_t base = 0;
    std::size_t size = 0;
};

[[nodiscard]] client_image_range resolve_client_image() noexcept {
    client_image_range range{};
    HMODULE module = ::GetModuleHandleW(nullptr);
    if (module == nullptr) {
        return range;
    }
    const auto* image = reinterpret_cast<const std::byte*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return range;
    }
    const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + dos->e_lfanew);
    if (headers->Signature != IMAGE_NT_SIGNATURE) {
        return range;
    }
    range.base = reinterpret_cast<std::uintptr_t>(module);
    range.size = headers->OptionalHeader.SizeOfImage;
    return range;
}

} // namespace

bool client_image_contains(std::uintptr_t address) noexcept {
    // The client is not relocated while it runs, so this is resolved once.
    static const client_image_range image = resolve_client_image();
    return image.size != 0 && address >= image.base && address - image.base < image.size;
}

bool has_access(
    std::uintptr_t address,
    std::size_t size,
    bool write,
    bool execute) noexcept {
    if (address == 0 || size == 0 || address + size < address) {
        return false;
    }
    std::uintptr_t current = address;
    const std::uintptr_t end = address + size;
    while (current < end) {
        MEMORY_BASIC_INFORMATION information{};
        if (::VirtualQuery(
                reinterpret_cast<const void*>(current),
                &information,
                sizeof(information)) != sizeof(information) ||
            information.State != MEM_COMMIT ||
            (information.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
            return false;
        }
        const DWORD protection = information.Protect & 0xFFU;
        const bool readable = protection == PAGE_READONLY || protection == PAGE_READWRITE ||
            protection == PAGE_WRITECOPY || protection == PAGE_EXECUTE_READ ||
            protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
        const bool writable = protection == PAGE_READWRITE || protection == PAGE_WRITECOPY ||
            protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
        const bool executable = protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ ||
            protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
        if (!readable || (write && !writable) || (execute && !executable)) {
            return false;
        }
        const std::uintptr_t region_end =
            reinterpret_cast<std::uintptr_t>(information.BaseAddress) + information.RegionSize;
        if (region_end <= current) {
            return false;
        }
        current = std::min(region_end, end);
    }
    return true;
}

bool read_pointer(std::uintptr_t address, std::uintptr_t& value) noexcept {
    value = 0;
    if (!has_access(address, sizeof(value), false)) {
        return false;
    }
    __try {
        value = *reinterpret_cast<const std::uintptr_t*>(address);
        return value != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        value = 0;
        return false;
    }
}

} // namespace arcane::agent::native_memory
