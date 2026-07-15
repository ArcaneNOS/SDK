#include "login_authorization_hook.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

#include <arcane/contracts/client_contract.generated.hpp>
#include <arcane/contracts/delphi_runtime_contract.hpp>
#include <arcane/contracts/login_startup_contract.hpp>

#include "hooking/exact_byte_patch.hpp"
#include "login_packet_rewriter.hpp"

namespace arcane::agent {
namespace {

extern "C" {
std::uintptr_t arcane_login_original_send = 0;
std::uintptr_t arcane_login_ansi_from_pchar_len = 0;
std::uintptr_t arcane_login_ansi_clear = 0;
}

alignas(4) volatile LONG installation_state = 0;

constexpr std::uint32_t symbol_rva(std::string_view name) noexcept {
    for (const contracts::symbol_contract& symbol : contracts::symbols) {
        if (symbol.name == name) {
            return symbol.rva;
        }
    }
    return 0;
}

constexpr std::uint32_t packet_send_rva = symbol_rva("PacketSend");
constexpr std::array<std::uint32_t, 2> callsite_rvas{
    symbol_rva("NoS0577PacketSendExtra"),
    symbol_rva("NoS0577PacketSendBase"),
};
constexpr std::array<std::array<std::byte, 5>, 2> callsite_signatures{{
    {std::byte{0xE8}, std::byte{0x0C}, std::byte{0xF2}, std::byte{0xFF}, std::byte{0xFF}},
    {std::byte{0xE8}, std::byte{0xFC}, std::byte{0xF1}, std::byte{0xFF}, std::byte{0xFF}},
}};

static_assert(packet_send_rva == 0x000EB078U);
static_assert(callsite_rvas[0] == 0x000EBE67U);
static_assert(callsite_rvas[1] == 0x000EBE77U);

[[nodiscard]] bool executable_memory(const void* address, std::size_t size) noexcept {
    MEMORY_BASIC_INFORMATION information{};
    if (::VirtualQuery(address, &information, sizeof(information)) != sizeof(information) ||
        information.State != MEM_COMMIT || (information.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
        return false;
    }
    const DWORD protection = information.Protect & 0xFFU;
    const bool executable = protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ ||
        protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
    const auto begin = reinterpret_cast<std::uintptr_t>(address);
    const auto region_end = reinterpret_cast<std::uintptr_t>(information.BaseAddress) +
        information.RegionSize;
    return executable && size <= region_end - begin;
}

template <std::size_t Size>
[[nodiscard]] bool exact_bytes(
    const std::byte* address,
    const std::array<std::byte, Size>& expected,
    std::size_t count = Size) noexcept {
    return count <= Size && executable_memory(address, count) &&
        std::memcmp(address, expected.data(), count) == 0;
}

[[nodiscard]] std::uintptr_t call_target(const std::byte* callsite) noexcept {
    std::int32_t displacement = 0;
    std::memcpy(&displacement, callsite + 1, sizeof(displacement));
    return reinterpret_cast<std::uintptr_t>(callsite + 5) + displacement;
}

[[nodiscard]] bool patch_call_operand(
    std::byte* callsite,
    std::uintptr_t replacement) noexcept {
    auto* operand = reinterpret_cast<volatile LONG*>(callsite + 1);
    if ((reinterpret_cast<std::uintptr_t>(operand) % alignof(LONG)) != 0) {
        return false;
    }

    const std::uintptr_t next_instruction = reinterpret_cast<std::uintptr_t>(callsite + 5);
    const std::uint32_t replacement_bits =
        static_cast<std::uint32_t>(replacement - next_instruction);
    const LONG replacement_displacement = std::bit_cast<LONG>(replacement_bits);

    DWORD previous_protection = 0;
    if (::VirtualProtect(callsite, 5, PAGE_EXECUTE_READWRITE, &previous_protection) == FALSE) {
        return false;
    }
    ::InterlockedExchange(operand, replacement_displacement);
    const BOOL flushed = ::FlushInstructionCache(::GetCurrentProcess(), callsite, 5);
    DWORD ignored = 0;
    const BOOL restored = ::VirtualProtect(callsite, 5, previous_protection, &ignored);
    return flushed != FALSE && restored != FALSE;
}

[[nodiscard]] bool copy_delphi_string(
    const char* source,
    char* destination,
    std::size_t capacity,
    std::size_t& length) noexcept {
    length = 0;
    if (source == nullptr || destination == nullptr || capacity == 0) {
        return false;
    }
    __try {
        const std::int32_t signed_length = *(reinterpret_cast<const std::int32_t*>(source) - 1);
        if (signed_length <= 0 || static_cast<std::size_t>(signed_length) >= capacity) {
            return false;
        }
        length = static_cast<std::size_t>(signed_length);
        std::memcpy(destination, source, length);
        destination[length] = '\0';
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        length = 0;
        return false;
    }
}

extern "C" char* __cdecl arcane_rewrite_login_packet_alloc(const char* packet) noexcept {
    std::array<char, maximum_login_packet_size> input{};
    std::size_t input_size = 0;
    if (!copy_delphi_string(packet, input.data(), input.size(), input_size)) {
        return nullptr;
    }

    rewritten_login_packet rewritten{};
    if (!login_packet_rewriter::rewrite(
            std::string_view(input.data(), input_size), contracts::sha256_hex, rewritten)) {
        ::SecureZeroMemory(input.data(), input.size());
        return nullptr;
    }

    char* result = nullptr;
    char** destination = &result;
    const char* source = rewritten.bytes.data();
    const std::uint32_t byte_count = static_cast<std::uint32_t>(rewritten.size);
    const std::uintptr_t string_function = arcane_login_ansi_from_pchar_len;
    __asm {
        mov eax, destination
        mov edx, source
        mov ecx, byte_count
        call string_function
    }

    ::SecureZeroMemory(input.data(), input.size());
    ::SecureZeroMemory(rewritten.bytes.data(), rewritten.bytes.size());
    return result;
}

extern "C" __declspec(naked) void arcane_login_packet_send_hook() {
    __asm {
        push ebx
        push esi
        mov ebx, eax
        mov esi, edx

        push edx
        call arcane_rewrite_login_packet_alloc
        add esp, 4
        test eax, eax
        jz use_original_packet
        mov edx, eax
        jmp packet_selected

    use_original_packet:
        mov edx, esi

    packet_selected:
        mov esi, eax
        mov eax, ebx
        call dword ptr [arcane_login_original_send]

        push eax
        test esi, esi
        jz release_complete
        push esi
        mov eax, esp
        call dword ptr [arcane_login_ansi_clear]
        add esp, 4

    release_complete:
        pop eax
        pop esi
        pop ebx
        ret
    }
}

} // namespace

bool install_login_authorization_hook() noexcept {
    const LONG current = ::InterlockedCompareExchange(&installation_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }

    const auto base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || packet_send_rva == 0 || callsite_rvas[0] == 0 || callsite_rvas[1] == 0) {
        ::InterlockedExchange(&installation_state, 0);
        return false;
    }

    const auto* from_pchar = reinterpret_cast<const std::byte*>(
        base + contracts::delphi::ansi_from_pchar_len.rva);
    const auto* clear = reinterpret_cast<const std::byte*>(base + contracts::delphi::ansi_clear.rva);
    if (!exact_bytes(
            from_pchar,
            contracts::delphi::ansi_from_pchar_len.entry_signature,
            contracts::delphi::ansi_from_pchar_len.signature_size) ||
        !exact_bytes(
            clear,
            contracts::delphi::ansi_clear.entry_signature,
            contracts::delphi::ansi_clear.signature_size)) {
        ::InterlockedExchange(&installation_state, 0);
        return false;
    }

    std::array<std::byte*, 2> callsites{};
    for (std::size_t index = 0; index < callsites.size(); ++index) {
        callsites[index] = reinterpret_cast<std::byte*>(base + callsite_rvas[index]);
        if (!exact_bytes(callsites[index], callsite_signatures[index]) ||
            call_target(callsites[index]) != base + packet_send_rva) {
            ::InterlockedExchange(&installation_state, 0);
            return false;
        }
    }

    const auto* language_compare = reinterpret_cast<const std::byte*>(
        base + contracts::login_startup::language_compare_rva);
    if (!exact_bytes(language_compare, contracts::login_startup::language_compare)) {
        ::InterlockedExchange(&installation_state, 0);
        return false;
    }

    arcane_login_original_send = base + packet_send_rva;
    arcane_login_ansi_from_pchar_len = base + contracts::delphi::ansi_from_pchar_len.rva;
    arcane_login_ansi_clear = base + contracts::delphi::ansi_clear.rva;

    if (!patch_call_operand(callsites[0], reinterpret_cast<std::uintptr_t>(arcane_login_packet_send_hook))) {
        ::InterlockedExchange(&installation_state, 0);
        return false;
    }
    if (!patch_call_operand(callsites[1], reinterpret_cast<std::uintptr_t>(arcane_login_packet_send_hook))) {
        const bool rolled_back = patch_call_operand(callsites[0], base + packet_send_rva);
        (void)rolled_back;
        ::InterlockedExchange(&installation_state, 0);
        return false;
    }


    hooking::exact_byte_patch_spec language_gate{};
    language_gate.target = reinterpret_cast<std::byte*>(
        base + contracts::login_startup::language_gate_rva);
    std::copy(
        contracts::login_startup::stock_gate.begin(),
        contracts::login_startup::stock_gate.end(),
        language_gate.stock.begin());
    std::copy(
        contracts::login_startup::sdk_gate.begin(),
        contracts::login_startup::sdk_gate.end(),
        language_gate.patched.begin());
    language_gate.size = contracts::login_startup::stock_gate.size();
    language_gate.instruction_begin = language_compare;
    language_gate.instruction_size =
        contracts::login_startup::language_compare.size() + language_gate.size;
    const std::array<hooking::exact_byte_patch_spec, 1> startup_patches{language_gate};
    if (!hooking::update_exact_byte_patches(startup_patches, true)) {
        const bool second_rolled_back = patch_call_operand(callsites[1], base + packet_send_rva);
        const bool first_rolled_back = patch_call_operand(callsites[0], base + packet_send_rva);
        (void)second_rolled_back;
        (void)first_rolled_back;
        ::InterlockedExchange(&installation_state, 0);
        return false;
    }

    ::InterlockedExchange(&installation_state, 2);
    return true;
}

} // namespace arcane::agent
