#include "native_memory.hpp"

#include <Windows.h>

#include <algorithm>

namespace arcane::agent::native_memory {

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
