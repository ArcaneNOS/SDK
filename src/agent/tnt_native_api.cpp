#include "tnt_native_api.hpp"

#include <Windows.h>

#include <array>
#include <cstring>
#include <limits>

#include <arcane/contracts/tnt_native_contract.hpp>

#include "native_memory.hpp"

namespace arcane::agent::tnt_native {
namespace {

alignas(4) volatile LONG contract_state = 0;

[[nodiscard]] bool checked_int16(std::int32_t value, std::int16_t& output) noexcept {
    if (value < std::numeric_limits<std::int16_t>::min() ||
        value > std::numeric_limits<std::int16_t>::max()) {
        return false;
    }
    output = static_cast<std::int16_t>(value);
    return true;
}

} // namespace

bool verify_contract(std::uintptr_t module_base) noexcept {
    const LONG state = ::InterlockedCompareExchange(&contract_state, 0, 0);
    if (state != 0) {
        return state == 1;
    }
    if (module_base == 0) {
        return false;
    }
    for (const contracts::tnt::function_contract& function : contracts::tnt::functions) {
        const std::uintptr_t address = module_base + function.rva;
        if (!native_memory::has_access(address, function.signature_size, false, true) ||
            std::memcmp(
                reinterpret_cast<const void*>(address),
                function.entry_signature.data(),
                function.signature_size) != 0) {
            ::InterlockedExchange(&contract_state, -1);
            return false;
        }
    }
    ::InterlockedExchange(&contract_state, 1);
    return true;
}

bool live_object(
    std::uintptr_t object,
    std::size_t required_size,
    bool writable) noexcept {
    if (!native_memory::has_access(object, required_size, writable)) {
        return false;
    }
    std::uintptr_t vtable = 0;
    std::uintptr_t first_virtual = 0;
    if (!native_memory::read_pointer(object, vtable) ||
        !native_memory::read_pointer(vtable, first_virtual)) {
        return false;
    }
    return native_memory::has_access(first_virtual, 1, false, true);
}

bool read_bounds(std::uintptr_t object, ui::bounds& output) noexcept {
    output = {};
    if (!live_object(object, 0x18U, false)) {
        return false;
    }
    __try {
        const std::uint32_t start =
            *reinterpret_cast<const std::uint32_t*>(object + 0x10U);
        const std::uint32_t end =
            *reinterpret_cast<const std::uint32_t*>(object + 0x14U);
        const std::int32_t left = static_cast<std::int16_t>(start & 0xFFFFU);
        const std::int32_t top = static_cast<std::int16_t>(start >> 16U);
        const std::int32_t right = static_cast<std::int16_t>(end & 0xFFFFU);
        const std::int32_t bottom = static_cast<std::int16_t>(end >> 16U);
        if (right <= left || bottom <= top) {
            return false;
        }
        output = ui::bounds{left, top, right - left, bottom - top};
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        output = {};
        return false;
    }
}

bool set_bounds(
    std::uintptr_t module_base,
    std::uintptr_t object,
    const ui::bounds& value) noexcept {
    if (!verify_contract(module_base) || !live_object(object, 0x18U, true) ||
        value.width <= 0 || value.height <= 0) {
        return false;
    }
    std::int16_t left = 0;
    std::int16_t top = 0;
    std::int16_t right = 0;
    std::int16_t bottom = 0;
    if (!checked_int16(value.x, left) || !checked_int16(value.y, top) ||
        !checked_int16(value.x + value.width, right) ||
        !checked_int16(value.y + value.height, bottom)) {
        return false;
    }
    const std::array<std::uint32_t, 2> rectangle{{
        static_cast<std::uint16_t>(left) |
            (static_cast<std::uint32_t>(static_cast<std::uint16_t>(top)) << 16U),
        static_cast<std::uint16_t>(right) |
            (static_cast<std::uint32_t>(static_cast<std::uint16_t>(bottom)) << 16U),
    }};
    const std::uintptr_t function = module_base + contracts::tnt::set_bounds_rva;
    __try {
        const void* rectangle_pointer = rectangle.data();
        __asm {
            mov eax, object
            mov edx, rectangle_pointer
            call function
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace arcane::agent::tnt_native
