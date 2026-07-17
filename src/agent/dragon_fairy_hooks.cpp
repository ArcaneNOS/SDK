#include "dragon_fairy_hooks.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <string_view>

#include <arcane/contracts/dragon_fairy_contract.hpp>
#include <arcane/ipc/protocol.hpp>
#include <arcane/memory/unique_handle.hpp>

#include "feature_gate.hpp"
#include "hooking/inline_detour.hpp"
#include "native_memory.hpp"

namespace arcane::agent {
namespace {

constexpr std::size_t archive_header_size = 0x15U;
constexpr std::size_t archive_count_offset = 0x10U;
constexpr std::size_t archive_entry_size = 8U;
constexpr std::size_t maximum_archive_entries = 4U * 1024U * 1024U;
constexpr std::size_t archive_rows_per_read = 512U;

std::uintptr_t fairy_setup_original = 0;
std::uintptr_t fairy_setup_continue = 0;
std::uintptr_t solid_render_continue = 0;
volatile LONG required_assets_available = 0;

[[nodiscard]] bool build_client_data_path(
    std::wstring_view archive,
    std::array<wchar_t, 32'768>& output) noexcept {
    const DWORD written = ::GetModuleFileNameW(
        nullptr, output.data(), static_cast<DWORD>(output.size()));
    if (written == 0 || written >= output.size() - 1U) {
        return false;
    }
    std::size_t directory_end = written;
    while (directory_end != 0 && output[directory_end - 1U] != L'\\' &&
           output[directory_end - 1U] != L'/') {
        --directory_end;
    }
    constexpr std::wstring_view data_directory = L"NostaleData\\";
    const std::size_t required =
        directory_end + data_directory.size() + archive.size() + 1U;
    if (directory_end == 0 || required > output.size()) {
        return false;
    }
    std::copy(data_directory.begin(), data_directory.end(), output.begin() + directory_end);
    std::copy(
        archive.begin(), archive.end(),
        output.begin() + directory_end + data_directory.size());
    output[required - 1U] = L'\0';
    return true;
}

[[nodiscard]] bool archive_contains_both(
    std::wstring_view archive,
    std::uint32_t first,
    std::uint32_t second) noexcept {
    std::array<wchar_t, 32'768> path{};
    if (!build_client_data_path(archive, path)) {
        return false;
    }
    memory::unique_handle file(::CreateFileW(
        path.data(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (!file) {
        return false;
    }

    LARGE_INTEGER file_size{};
    std::array<std::byte, archive_header_size> header{};
    DWORD read = 0;
    if (::GetFileSizeEx(file.get(), &file_size) == FALSE ||
        file_size.QuadPart < static_cast<LONGLONG>(archive_header_size) ||
        ::ReadFile(
            file.get(), header.data(), static_cast<DWORD>(header.size()), &read, nullptr) == FALSE ||
        read != header.size() ||
        std::memcmp(header.data(), "NT Data", 7U) != 0) {
        return false;
    }

    std::uint32_t entry_count = 0;
    std::memcpy(
        &entry_count, header.data() + archive_count_offset, sizeof(entry_count));
    const std::uint64_t table_bytes =
        static_cast<std::uint64_t>(entry_count) * archive_entry_size;
    if (entry_count == 0 || entry_count > maximum_archive_entries ||
        table_bytes > static_cast<std::uint64_t>(file_size.QuadPart) - archive_header_size) {
        return false;
    }

    bool found_first = false;
    bool found_second = false;
    std::array<std::byte, archive_rows_per_read * archive_entry_size> rows{};
    std::uint32_t remaining = entry_count;
    while (remaining != 0 && (!found_first || !found_second)) {
        const std::uint32_t row_count = static_cast<std::uint32_t>(
            std::min<std::size_t>(remaining, archive_rows_per_read));
        const DWORD byte_count = row_count * static_cast<DWORD>(archive_entry_size);
        read = 0;
        if (::ReadFile(file.get(), rows.data(), byte_count, &read, nullptr) == FALSE ||
            read != byte_count) {
            return false;
        }
        for (std::uint32_t index = 0; index < row_count; ++index) {
            std::uint32_t identifier = 0;
            std::memcpy(
                &identifier, rows.data() + index * archive_entry_size, sizeof(identifier));
            found_first = found_first || identifier == first;
            found_second = found_second || identifier == second;
        }
        remaining -= row_count;
    }
    return found_first && found_second;
}

[[nodiscard]] bool verify_required_assets() noexcept {
    using namespace contracts::dragon_fairy;
    return archive_contains_both(
               L"NStgeData.NOS", render_key, water_effect_geometry_key) &&
        archive_contains_both(
               L"NStpeData03.NOS", render_key, water_effect_texture_key);
}

[[nodiscard]] bool dragon_fairy_enabled() noexcept {
    return ::InterlockedCompareExchange(&required_assets_available, 0, 0) != 0 &&
        feature_enabled(ipc::feature_id::dragon_fairy);
}

extern "C" void __cdecl arcane_apply_dragon_fairy_visual(
    std::uintptr_t visual,
    std::uint32_t requested_visual_id) noexcept {
    using namespace contracts::dragon_fairy;
    if (!dragon_fairy_enabled() || requested_visual_id != custom_visual_id || visual == 0 ||
        !native_memory::has_access(visual + 0x44U, 0x38U, true)) {
        return;
    }
    __try {
        *reinterpret_cast<std::uint32_t*>(visual + 0x78U) = stock_visual_id;
        *reinterpret_cast<std::uint32_t*>(visual + 0x44U) = render_key;
        *reinterpret_cast<std::uint32_t*>(visual + 0x48U) = scale_bits;
        *reinterpret_cast<std::uint32_t*>(visual + 0x4CU) = water_effect_texture_key;
        *reinterpret_cast<std::uint32_t*>(visual + 0x50U) = water_effect_geometry_key;
        *reinterpret_cast<std::uint32_t*>(visual + 0x74U) = 0xFFFFFFFFU;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

extern "C" void __cdecl arcane_apply_dragon_fairy_render(std::uintptr_t child) noexcept {
    using namespace contracts::dragon_fairy;
    if (child == 0) {
        return;
    }
    // FUN_00498c14 is the stock effect renderer and immediately consumes the
    // same child. SEH protects the override; VirtualQuery here only adds a
    // system query for every rendered effect.
    __try {
        if (*reinterpret_cast<const std::uint32_t*>(child + 0x10U) != render_key ||
            !dragon_fairy_enabled()) {
            return;
        }
        *reinterpret_cast<std::uint8_t*>(child + 0x05U) = 0x04U;
        *reinterpret_cast<std::uint32_t*>(child + 0x08U) = solid_source_blend;
        *reinterpret_cast<std::uint32_t*>(child + 0x0CU) = solid_destination_blend;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

extern "C" __declspec(naked) void arcane_fairy_setup_hook() {
    __asm {
        // This is a JMP detour over a Delphi register-call instruction. Copy the
        // four caller arguments before invoking stock, then consume the originals
        // exactly as the stock callee's `ret 10h` would have done.
        push ebp
        mov ebp, esp
        push ebx
        push esi
        mov ebx, eax
        mov esi, dword ptr [ebp + 0x0C]

        push dword ptr [ebp + 0x10]
        push dword ptr [ebp + 0x0C]
        push dword ptr [ebp + 0x08]
        push dword ptr [ebp + 0x04]
        call dword ptr [fairy_setup_original]

        push esi
        push ebx
        call arcane_apply_dragon_fairy_visual
        add esp, 8

        pop esi
        pop ebx
        pop ebp
        add esp, 0x10
        jmp dword ptr [fairy_setup_continue]
    }
}

extern "C" __declspec(naked) void arcane_dragon_fairy_solid_render_hook() {
    __asm {
        pushfd
        pushad
        push eax
        call arcane_apply_dragon_fairy_render
        add esp, 4
        popad
        popfd

        push ebp
        mov ebp, esp
        add esp, -0x4C
        jmp dword ptr [solid_render_continue]
    }
}

} // namespace

bool install_dragon_fairy_hooks() noexcept {
    using hooking::inline_detour_spec;
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return false;
    }

    fairy_setup_original = base + contracts::dragon_fairy::setup_original_rva;
    fairy_setup_continue = base + contracts::dragon_fairy::setup_continue_rva;
    solid_render_continue = base + contracts::dragon_fairy::solid_render_continue_rva;
    ::InterlockedExchange(
        &required_assets_available, verify_required_assets() ? 1 : 0);

    std::array<inline_detour_spec, 2> specifications{};
    specifications[0].target = reinterpret_cast<std::byte*>(
        base + contracts::dragon_fairy::setup_call_rva);
    specifications[0].hook = arcane_fairy_setup_hook;
    specifications[0].overwrite_size = contracts::dragon_fairy::setup_call_bytes.size();
    std::copy(
        contracts::dragon_fairy::setup_call_bytes.begin(),
        contracts::dragon_fairy::setup_call_bytes.end(),
        specifications[0].expected.begin());

    specifications[1].target = reinterpret_cast<std::byte*>(
        base + contracts::dragon_fairy::solid_render_rva);
    specifications[1].hook = arcane_dragon_fairy_solid_render_hook;
    specifications[1].overwrite_size = contracts::dragon_fairy::solid_render_prologue.size();
    std::copy(
        contracts::dragon_fairy::solid_render_prologue.begin(),
        contracts::dragon_fairy::solid_render_prologue.end(),
        specifications[1].expected.begin());

    std::array<hooking::installed_inline_detour, 2> installed{};
    return hooking::install_inline_detours(specifications, installed);
}

} // namespace arcane::agent
