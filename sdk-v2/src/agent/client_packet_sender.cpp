#include "client_packet_sender.hpp"

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>

#include <arcane/contracts/client_contract.generated.hpp>
#include <arcane/contracts/delphi_runtime_contract.hpp>
#include <arcane/ipc/protocol.hpp>

#include "packet_bridge_hook.hpp"

namespace arcane::agent {
namespace {

constexpr std::uint32_t symbol_rva(std::string_view name) noexcept {
    for (const contracts::symbol_contract& symbol : contracts::symbols) {
        if (symbol.name == name) {
            return symbol.rva;
        }
    }
    return 0;
}

constexpr std::uint32_t packet_send_rva = symbol_rva("PacketSend");
constexpr std::uint32_t packet_this_rva = symbol_rva("PacketThis");
static_assert(packet_send_rva == 0x000EB078U);
static_assert(packet_this_rva == 0x0015A454U);

[[nodiscard]] bool readable(const void* address, std::size_t size, bool execute = false) noexcept {
    MEMORY_BASIC_INFORMATION information{};
    if (address == nullptr || size == 0 ||
        ::VirtualQuery(address, &information, sizeof(information)) != sizeof(information) ||
        information.State != MEM_COMMIT ||
        (information.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
        return false;
    }
    const DWORD protection = information.Protect & 0xFFU;
    const bool can_read = protection == PAGE_READONLY || protection == PAGE_READWRITE ||
        protection == PAGE_WRITECOPY || protection == PAGE_EXECUTE_READ ||
        protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
    const bool can_execute = protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ ||
        protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
    const auto begin = reinterpret_cast<std::uintptr_t>(address);
    const auto end = reinterpret_cast<std::uintptr_t>(information.BaseAddress) + information.RegionSize;
    return can_read && (!execute || can_execute) && begin <= end && size <= end - begin;
}

template <std::size_t Size>
[[nodiscard]] bool exact_bytes(
    const std::byte* address,
    const std::array<std::byte, Size>& signature,
    std::size_t count = Size) noexcept {
    return count <= Size && readable(address, count, true) &&
        std::memcmp(address, signature.data(), count) == 0;
}

[[nodiscard]] bool resolve_packet_context(std::uintptr_t location, std::uintptr_t& context) noexcept {
    context = location;
    __try {
        for (std::size_t depth = 0; depth < 3; ++depth) {
            if (!readable(reinterpret_cast<const void*>(context), sizeof(std::uintptr_t))) {
                context = 0;
                return false;
            }
            context = *reinterpret_cast<const std::uintptr_t*>(context);
            if (context == 0) {
                return false;
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        context = 0;
        return false;
    }
}

} // namespace

bool send_client_packet(const char* packet, std::size_t size) noexcept {
    if (packet == nullptr || size == 0 || size > ipc::max_payload_size ||
        size > std::numeric_limits<std::uint32_t>::max()) {
        return false;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return false;
    }
    // PacketSend is detoured before any host-originated command can reach this
    // function. Calling or validating the patched entry as though it still held
    // the stock prologue makes every SDK packet fail closed. The packet bridge
    // owns an executable trampoline containing that exact original prologue, so
    // validate and call the owned target instead.
    const std::uintptr_t original_packet_send = original_packet_send_target();
    const std::uintptr_t packet_send_target = installed_packet_send_target();
    const auto* packet_send = reinterpret_cast<const std::byte*>(original_packet_send);
    const std::array<std::byte, 6> packet_send_signature{
        std::byte{0x53}, std::byte{0x56}, std::byte{0x8B},
        std::byte{0xF2}, std::byte{0x8B}, std::byte{0xD8}};
    const auto* from_pchar = reinterpret_cast<const std::byte*>(
        base + contracts::delphi::ansi_from_pchar_len.rva);
    const auto* clear = reinterpret_cast<const std::byte*>(base + contracts::delphi::ansi_clear.rva);
    if (packet_send_target == 0 || original_packet_send == 0 ||
        !exact_bytes(packet_send, packet_send_signature) ||
        !exact_bytes(
            from_pchar,
            contracts::delphi::ansi_from_pchar_len.entry_signature,
            contracts::delphi::ansi_from_pchar_len.signature_size) ||
        !exact_bytes(
            clear,
            contracts::delphi::ansi_clear.entry_signature,
            contracts::delphi::ansi_clear.signature_size)) {
        return false;
    }

    std::uintptr_t context = 0;
    if (!resolve_packet_context(base + packet_this_rva, context)) {
        return false;
    }

    char* delphi_packet = nullptr;
    char** destination = &delphi_packet;
    const std::uint32_t byte_count = static_cast<std::uint32_t>(size);
    const std::uintptr_t allocate = reinterpret_cast<std::uintptr_t>(from_pchar);
    const std::uintptr_t send = reinterpret_cast<std::uintptr_t>(packet_send);
    const std::uintptr_t release = reinterpret_cast<std::uintptr_t>(clear);
    __try {
        __asm {
            mov eax, destination
            mov edx, packet
            mov ecx, byte_count
            call allocate
        }
        if (delphi_packet == nullptr) {
            return false;
        }
        __asm {
            mov eax, context
            mov edx, delphi_packet
            call send
        }
        __asm {
            lea eax, delphi_packet
            call release
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (delphi_packet != nullptr) {
            __try {
                __asm {
                    lea eax, delphi_packet
                    call release
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
        }
        return false;
    }
}

} // namespace arcane::agent
