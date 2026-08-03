#include "raid_map_transition_screen.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include <arcane/contracts/map_transition_screen_contract.hpp>

#include "hooking/exact_byte_patch.hpp"

namespace arcane::agent {
namespace {

using hooking::exact_byte_patch_spec;

[[nodiscard]] exact_byte_patch_spec entry_spec(
    std::uintptr_t base,
    std::uint32_t rva,
    const std::array<std::byte, 8>& stock) noexcept {
    using namespace contracts::map_transition_screen;
    exact_byte_patch_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(base + rva);
    std::copy(stock.begin(), stock.end(), specification.stock.begin());
    std::copy(sdk_never_matches.begin(), sdk_never_matches.end(),
        specification.patched.begin());
    specification.size = stock.size();
    // Data, not code: there is no instruction here to hold threads out of.
    specification.instruction_begin = nullptr;
    specification.instruction_size = 0;
    return specification;
}

} // namespace

bool install_raid_map_transition_screen_patch() noexcept {
    using namespace contracts::map_transition_screen;
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return false;
    }

    // Both rows go together or neither does - update_exact_byte_patches verifies
    // every member before the first write and rolls back if one fails, so a
    // client whose table is laid out differently is left completely untouched.
    const std::array<exact_byte_patch_spec, 2> specifications{
        entry_spec(base, entry_4_rva, stock_entry_4),
        entry_spec(base, entry_5_rva, stock_entry_5)};
    return hooking::update_exact_byte_patches(specifications, true);
}

} // namespace arcane::agent
