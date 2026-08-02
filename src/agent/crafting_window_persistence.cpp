#include "crafting_window_persistence.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include <arcane/contracts/crafting_window_contract.hpp>

#include "hooking/exact_byte_patch.hpp"

namespace arcane::agent {
namespace {

using hooking::exact_byte_patch_spec;

} // namespace

bool install_crafting_window_persistence() noexcept {
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return false;
    }

    exact_byte_patch_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(
        base + contracts::crafting_window::produce_close_call_rva);
    std::copy(
        contracts::crafting_window::stock_close_call.begin(),
        contracts::crafting_window::stock_close_call.end(),
        specification.stock.begin());
    std::copy(
        contracts::crafting_window::sdk_keep_window_open.begin(),
        contracts::crafting_window::sdk_keep_window_open.end(),
        specification.patched.begin());
    specification.size = contracts::crafting_window::stock_close_call.size();
    specification.instruction_begin = specification.target;
    specification.instruction_size = specification.size;

    // update_exact_byte_patches verifies the stock bytes before it writes, so a
    // client this offset does not belong to is left untouched and this reports
    // failure rather than corrupting the produce path.
    const std::array<exact_byte_patch_spec, 1> specifications{specification};
    return hooking::update_exact_byte_patches(specifications, true);
}

} // namespace arcane::agent
