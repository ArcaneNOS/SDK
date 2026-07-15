#include "transport_runtime.hpp"

#include <WinSock2.h>
#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

#include <arcane/contracts/transport_contract.hpp>

#include "hooking/exact_byte_patch.hpp"
#include "transport_runtime_internal.hpp"

namespace arcane::agent::transport::detail {
namespace {

alignas(4) volatile LONG installation_state = 0;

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

[[nodiscard]] bool readable_memory(const void* address, std::size_t size) noexcept {
    MEMORY_BASIC_INFORMATION information{};
    if (address == nullptr || size == 0 ||
        ::VirtualQuery(address, &information, sizeof(information)) != sizeof(information) ||
        information.State != MEM_COMMIT ||
        (information.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
        return false;
    }
    const DWORD protection = information.Protect & 0xFFU;
    const bool readable = protection == PAGE_READONLY || protection == PAGE_READWRITE ||
        protection == PAGE_WRITECOPY || protection == PAGE_EXECUTE_READ ||
        protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
    const std::uintptr_t begin = reinterpret_cast<std::uintptr_t>(address);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(information.BaseAddress) +
        information.RegionSize;
    return readable && end >= begin && size <= end - begin;
}

template <std::size_t Size>
[[nodiscard]] bool exact_bytes(
    const std::byte* address,
    const std::array<std::byte, Size>& expected) noexcept {
    return executable_memory(address, expected.size()) &&
        std::memcmp(address, expected.data(), expected.size()) == 0;
}

[[nodiscard]] std::uintptr_t relative_call_target(const std::byte* callsite) noexcept {
    if (!executable_memory(callsite, 5) || callsite[0] != std::byte{0xE8}) {
        return 0;
    }
    std::int32_t displacement = 0;
    std::memcpy(&displacement, callsite + 1, sizeof(displacement));
    return static_cast<std::uintptr_t>(
        static_cast<std::intptr_t>(reinterpret_cast<std::uintptr_t>(callsite) + 5) +
        displacement);
}

template <std::size_t Size>
[[nodiscard]] std::uintptr_t resolve_import_target(
    std::uintptr_t base,
    std::uint32_t thunk_rva,
    const std::array<std::byte, Size>& signature) noexcept {
    static_assert(Size >= 6);
    const auto* thunk = reinterpret_cast<const std::byte*>(base + thunk_rva);
    if (!exact_bytes(thunk, signature)) {
        return 0;
    }
    std::uint32_t slot_address = 0;
    std::memcpy(&slot_address, thunk + 2, sizeof(slot_address));
    const auto* slot = reinterpret_cast<const std::uintptr_t*>(
        static_cast<std::uintptr_t>(slot_address));
    if (!readable_memory(slot, sizeof(*slot))) {
        return 0;
    }
    const std::uintptr_t target = *slot;
    return executable_memory(reinterpret_cast<const void*>(target), 1) ? target : 0;
}

[[nodiscard]] bool build_call_patch(
    std::byte* callsite,
    const std::array<std::byte, 5>& stock,
    const void* hook,
    hooking::exact_byte_patch_spec& output) noexcept {
    if (callsite == nullptr || hook == nullptr || stock[0] != std::byte{0xE8}) {
        return false;
    }
    const std::intptr_t next = static_cast<std::intptr_t>(
        reinterpret_cast<std::uintptr_t>(callsite) + 5);
    const std::intptr_t difference = reinterpret_cast<std::intptr_t>(hook) - next;
    if (difference < std::numeric_limits<std::int32_t>::min() ||
        difference > std::numeric_limits<std::int32_t>::max()) {
        return false;
    }
    const std::int32_t displacement = static_cast<std::int32_t>(difference);
    output = {};
    output.target = callsite;
    std::memcpy(output.stock.data(), stock.data(), stock.size());
    output.patched[0] = std::byte{0xE8};
    std::memcpy(output.patched.data() + 1, &displacement, sizeof(displacement));
    output.size = 5;
    output.instruction_begin = callsite;
    output.instruction_size = 5;
    return true;
}

extern "C" int WSAAPI arcane_transport_send(
    SOCKET socket,
    const char* data,
    int size,
    int flags) noexcept {
    return runtime_instance().send(socket, data, size, flags);
}

extern "C" int WSAAPI arcane_transport_receive(
    SOCKET socket,
    char* data,
    int size,
    int flags) noexcept {
    return runtime_instance().receive(socket, data, size, flags);
}

extern "C" int WSAAPI arcane_transport_select(
    int count,
    fd_set* read,
    fd_set* write,
    fd_set* except,
    const timeval* timeout) noexcept {
    return runtime_instance().select(count, read, write, except, timeout);
}

} // namespace

bool transport_runtime::install() noexcept {
    exclusive_lock guard(lock_);
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || !crypto_.initialize()) {
        return false;
    }

    const std::uintptr_t send_target = resolve_import_target(
        base,
        contracts::transport::send_thunk_rva,
        contracts::transport::send_thunk_signature);
    const std::uintptr_t receive_target = resolve_import_target(
        base,
        contracts::transport::receive_thunk_rva,
        contracts::transport::receive_thunk_signature);
    const std::uintptr_t select_target = resolve_import_target(
        base,
        contracts::transport::select_thunk_rva,
        contracts::transport::select_thunk_signature);
    if (send_target == 0 || receive_target == 0 || select_target == 0) {
        return false;
    }

    const std::array<std::byte*, 4> callsites{
        reinterpret_cast<std::byte*>(base + contracts::transport::send_call_rvas[0]),
        reinterpret_cast<std::byte*>(base + contracts::transport::send_call_rvas[1]),
        reinterpret_cast<std::byte*>(base + contracts::transport::receive_call_rva),
        reinterpret_cast<std::byte*>(base + contracts::transport::select_call_rva),
    };
    if (relative_call_target(callsites[0]) != base + contracts::transport::send_thunk_rva ||
        relative_call_target(callsites[1]) != base + contracts::transport::send_thunk_rva ||
        relative_call_target(callsites[2]) != base + contracts::transport::receive_thunk_rva ||
        relative_call_target(callsites[3]) != base + contracts::transport::select_thunk_rva) {
        return false;
    }

    sockets_.bind(
        reinterpret_cast<send_function>(send_target),
        reinterpret_cast<receive_function>(receive_target),
        reinterpret_cast<select_function>(select_target));
    std::array<hooking::exact_byte_patch_spec, 4> patches{};
    if (!build_call_patch(
            callsites[0],
            contracts::transport::send_call_signatures[0],
            arcane_transport_send,
            patches[0]) ||
        !build_call_patch(
            callsites[1],
            contracts::transport::send_call_signatures[1],
            arcane_transport_send,
            patches[1]) ||
        !build_call_patch(
            callsites[2],
            contracts::transport::receive_call_signature,
            arcane_transport_receive,
            patches[2]) ||
        !build_call_patch(
            callsites[3],
            contracts::transport::select_call_signature,
            arcane_transport_select,
            patches[3]) ||
        !hooking::update_exact_byte_patches(patches, true)) {
        sockets_.bind(nullptr, nullptr, nullptr);
        return false;
    }
    return true;
}

bool install_once() noexcept {
    const LONG current = ::InterlockedCompareExchange(&installation_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }
    if (!runtime_instance().install()) {
        ::InterlockedExchange(&installation_state, 0);
        return false;
    }
    ::InterlockedExchange(&installation_state, 2);
    return true;
}

void reset_if_installed() noexcept {
    if (::InterlockedCompareExchange(&installation_state, 0, 0) == 2) {
        runtime_instance().reset_sessions();
    }
}

} // namespace arcane::agent::transport::detail

namespace arcane::agent::transport {

bool install_transport_crypto_hooks() noexcept {
    return detail::install_once();
}

void reset_transport_crypto_sessions() noexcept {
    detail::reset_if_installed();
}

} // namespace arcane::agent::transport
