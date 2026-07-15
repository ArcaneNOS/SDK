#include "static_feature_patches.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <utility>

#include <arcane/contracts/item_buff_slot_contract.hpp>
#include <arcane/contracts/character_creation_contract.hpp>
#include <arcane/contracts/crafting_sp_contract.hpp>
#include <arcane/contracts/fps_timing_contract.hpp>
#include <arcane/contracts/standard_info_contract.hpp>
#include <arcane/contracts/upgrade_timing_contract.hpp>

#include "feature_gate.hpp"
#include "hooking/exact_byte_patch.hpp"
#include "native_memory.hpp"

namespace arcane::agent {
namespace {

using hooking::exact_byte_patch_spec;

alignas(4) volatile LONG fps_original_value = -1;
alignas(4) volatile LONG fps_patch_owned = 0;

[[nodiscard]] bool valid_fps_reference(
    std::uintptr_t base,
    std::uint32_t instruction_rva) noexcept {
    const std::uintptr_t instruction = base + instruction_rva;
    if (!native_memory::has_access(instruction, 5U, false, true)) {
        return false;
    }
    __try {
        std::uint32_t target = 0;
        std::memcpy(
            &target,
            reinterpret_cast<const void*>(instruction + 1U),
            sizeof(target));
        return *reinterpret_cast<const std::uint8_t*>(instruction) == 0xA3U &&
            target == static_cast<std::uint32_t>(
                base + contracts::fps_timing::timer_rva);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

[[nodiscard]] bool stock_fps_value(LONG value) noexcept {
    return std::find(
               contracts::fps_timing::stock_values_ms.begin(),
               contracts::fps_timing::stock_values_ms.end(),
               value) != contracts::fps_timing::stock_values_ms.end();
}

[[nodiscard]] bool update_fps_timing(bool enabled) noexcept {
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 || base + contracts::fps_timing::timer_rva > MAXDWORD ||
        !valid_fps_reference(
            base, contracts::fps_timing::indexed_selector_write_rva) ||
        !valid_fps_reference(
            base, contracts::fps_timing::fallback_selector_write_rva)) {
        return false;
    }
    const std::uintptr_t timer_address = base + contracts::fps_timing::timer_rva;
    if ((timer_address % alignof(LONG)) != 0 ||
        !native_memory::has_access(timer_address, sizeof(LONG), true)) {
        return false;
    }
    auto* timer = reinterpret_cast<volatile LONG*>(timer_address);
    if (enabled) {
        const LONG current = ::InterlockedCompareExchange(
            timer,
            contracts::fps_timing::unlocked_value_ms,
            contracts::fps_timing::unlocked_value_ms);
        if (current == contracts::fps_timing::unlocked_value_ms) {
            return true;
        }
        if (!stock_fps_value(current)) {
            return false;
        }
        ::InterlockedExchange(&fps_original_value, current);
        if (::InterlockedCompareExchange(
                timer,
                contracts::fps_timing::unlocked_value_ms,
                current) != current) {
            return false;
        }
        ::InterlockedExchange(&fps_patch_owned, 1);
        return true;
    }

    if (::InterlockedCompareExchange(&fps_patch_owned, 0, 0) == 0) {
        return true;
    }
    const LONG original = ::InterlockedCompareExchange(&fps_original_value, -1, -1);
    if (!stock_fps_value(original)) {
        return false;
    }
    const LONG previous = ::InterlockedCompareExchange(
        timer,
        original,
        contracts::fps_timing::unlocked_value_ms);
    if (previous != contracts::fps_timing::unlocked_value_ms &&
        !stock_fps_value(previous)) {
        return false;
    }
    ::InterlockedExchange(&fps_patch_owned, 0);
    ::InterlockedExchange(&fps_original_value, -1);
    return true;
}

[[nodiscard]] bool allowed_tail(std::byte value) noexcept {
    const std::uint8_t opcode = std::to_integer<std::uint8_t>(value);
    return (opcode >= 0x50U && opcode <= 0x57U) || opcode == 0x68U || opcode == 0x6AU;
}

template <typename T, std::size_t Size>
[[nodiscard]] bool exact_window(
    std::uintptr_t address,
    const std::array<T, Size>& stock,
    const std::array<T, Size>& patched) noexcept {
    static_assert(std::is_trivially_copyable_v<T>);
    constexpr std::size_t byte_size = sizeof(T) * Size;
    if (!native_memory::has_access(address, byte_size, false)) {
        return false;
    }
    __try {
        return std::memcmp(
                   reinterpret_cast<const void*>(address), stock.data(), byte_size) == 0 ||
            std::memcmp(
                   reinterpret_cast<const void*>(address), patched.data(), byte_size) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
void set_patch_bytes(
    exact_byte_patch_spec& specification,
    std::uintptr_t target,
    const T& stock,
    const T& patched,
    std::uintptr_t instruction_begin,
    std::size_t instruction_size) noexcept {
    static_assert(std::is_trivially_copyable_v<T>);
    static_assert(sizeof(T) <= 8U);
    specification.target = reinterpret_cast<std::byte*>(target);
    std::memcpy(specification.stock.data(), &stock, sizeof(T));
    std::memcpy(specification.patched.data(), &patched, sizeof(T));
    specification.size = sizeof(T);
    specification.instruction_begin =
        reinterpret_cast<const std::byte*>(instruction_begin);
    specification.instruction_size = instruction_size;
}

[[nodiscard]] bool build_character_creation_specs(
    std::array<exact_byte_patch_spec, 9>& output) noexcept {
    using namespace contracts::character_creation;
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0 ||
        !exact_window(base + constructor_requirement_rva, constructor_stock, constructor_sdk) ||
        !exact_window(base + selection_requirement_rva, selection_stock, selection_sdk) ||
        !exact_window(base + special_class_branch_rva, special_class_stock, special_class_sdk)) {
        return false;
    }

    std::size_t specification_index = 0;
    for (std::size_t index = 0; index < badge_literal_rvas.size(); ++index) {
        const std::uintptr_t literal = base + badge_literal_rvas[index];
        const auto& stock = (index % 2U) == 0U ? level_80 : level_81;
        if (!exact_window(literal, stock, level_56)) {
            return false;
        }
        const std::array<char16_t, 2> stock_digits{stock[3], stock[4]};
        const std::array<char16_t, 2> sdk_digits{level_56[3], level_56[4]};
        set_patch_bytes(
            output[specification_index++],
            literal + 3U * sizeof(char16_t),
            stock_digits,
            sdk_digits,
            literal,
            stock.size() * sizeof(char16_t));
    }

    const std::uint32_t level_80_value = 80U;
    const std::uint32_t level_81_value = 81U;
    const std::uint32_t level_56_value = 56U;
    set_patch_bytes(
        output[specification_index++],
        base + constructor_requirement_rva + 13U,
        level_80_value,
        level_56_value,
        base + constructor_requirement_rva,
        constructor_stock.size());
    for (const auto [offset, stock_value] :
         {std::pair{10U, level_81_value},
          std::pair{27U, level_80_value},
          std::pair{34U, level_80_value}}) {
        set_patch_bytes(
            output[specification_index++],
            base + selection_requirement_rva + offset,
            stock_value,
            level_56_value,
            base + selection_requirement_rva,
            selection_stock.size());
    }
    const std::array<std::byte, 2> branch_stock{std::byte{0x74}, std::byte{0x67}};
    const std::array<std::byte, 2> branch_sdk{std::byte{0x90}, std::byte{0x90}};
    set_patch_bytes(
        output[specification_index++],
        base + special_class_branch_rva + 7U,
        branch_stock,
        branch_sdk,
        base + special_class_branch_rva,
        special_class_stock.size());
    return specification_index == output.size();
}

[[nodiscard]] bool update_character_creation(bool enabled) noexcept {
    std::array<exact_byte_patch_spec, 9> specifications{};
    return build_character_creation_specs(specifications) &&
        hooking::update_exact_byte_patches(specifications, enabled);
}

[[nodiscard]] bool update_crafting_sp(bool enabled) noexcept {
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return false;
    }
    exact_byte_patch_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(
        base + contracts::crafting_sp::drop_gate_rva);
    std::copy(
        contracts::crafting_sp::stock_branch.begin(),
        contracts::crafting_sp::stock_branch.end(),
        specification.stock.begin());
    std::copy(
        contracts::crafting_sp::sdk_branch.begin(),
        contracts::crafting_sp::sdk_branch.end(),
        specification.patched.begin());
    specification.size = contracts::crafting_sp::stock_branch.size();
    specification.instruction_begin = specification.target;
    specification.instruction_size = specification.size;
    const std::array<exact_byte_patch_spec, 1> specifications{specification};
    return hooking::update_exact_byte_patches(specifications, enabled);
}

[[nodiscard]] bool build_upgrade_specs(
    std::array<exact_byte_patch_spec,
        contracts::upgrade_timing::duration_immediate_rvas.size()>& output) noexcept {
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return false;
    }
    const std::array<std::byte, 3> prefix{
        std::byte{0x6A}, std::byte{0xFE}, std::byte{0x68}};
    const std::uint32_t stock = contracts::upgrade_timing::stock_duration_ms;
    const std::uint32_t patched = contracts::upgrade_timing::sdk_duration_ms;

    for (std::size_t index = 0; index < output.size(); ++index) {
        const std::uintptr_t immediate =
            base + contracts::upgrade_timing::duration_immediate_rvas[index];
        if (!native_memory::has_access(immediate - prefix.size(), 8, false, true)) {
            return false;
        }
        __try {
            if (std::memcmp(
                    reinterpret_cast<const void*>(immediate - prefix.size()),
                    prefix.data(),
                    prefix.size()) != 0 ||
                !allowed_tail(*reinterpret_cast<const std::byte*>(immediate + 4))) {
                return false;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
        exact_byte_patch_spec& specification = output[index];
        specification.target = reinterpret_cast<std::byte*>(immediate);
        std::memcpy(specification.stock.data(), &stock, sizeof(stock));
        std::memcpy(specification.patched.data(), &patched, sizeof(patched));
        specification.size = sizeof(stock);
        specification.instruction_begin =
            reinterpret_cast<const std::byte*>(immediate - prefix.size());
        specification.instruction_size = 8;
    }
    return true;
}

[[nodiscard]] bool update_upgrade_timing(bool enabled) noexcept {
    std::array<exact_byte_patch_spec,
        contracts::upgrade_timing::duration_immediate_rvas.size()> specifications{};
    return build_upgrade_specs(specifications) &&
        hooking::update_exact_byte_patches(specifications, enabled);
}

[[nodiscard]] bool build_item_buff_slot_specs(
    std::array<exact_byte_patch_spec,
        contracts::item_buff_slots::comparison_rvas.size()>& output) noexcept {
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return false;
    }

    for (std::size_t index = 0; index < output.size(); ++index) {
        const std::uintptr_t comparison =
            base + contracts::item_buff_slots::comparison_rvas[index];
        if (!native_memory::has_access(
                comparison, contracts::item_buff_slots::stock_comparison.size(), false, true)) {
            return false;
        }

        exact_byte_patch_spec& specification = output[index];
        specification.target = reinterpret_cast<std::byte*>(comparison);
        std::copy(
            contracts::item_buff_slots::stock_comparison.begin(),
            contracts::item_buff_slots::stock_comparison.end(),
            specification.stock.begin());
        std::copy(
            contracts::item_buff_slots::six_slot_comparison.begin(),
            contracts::item_buff_slots::six_slot_comparison.end(),
            specification.patched.begin());
        specification.size = contracts::item_buff_slots::stock_comparison.size();
        specification.instruction_begin = reinterpret_cast<const std::byte*>(comparison);
        specification.instruction_size = specification.size;
    }
    return true;
}

[[nodiscard]] bool update_item_buff_slots(bool enabled) noexcept {
    std::array<exact_byte_patch_spec,
        contracts::item_buff_slots::comparison_rvas.size()> specifications{};
    return build_item_buff_slot_specs(specifications) &&
        hooking::update_exact_byte_patches(specifications, enabled);
}

[[nodiscard]] bool build_standard_info_specs(
    std::array<exact_byte_patch_spec, 13>& output) noexcept {
    using namespace contracts::standard_info;
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        return false;
    }

    set_patch_bytes(
        output[0],
        base + base_offset_immediate_rva,
        stock_base_offset,
        sdk_base_offset,
        base + base_offset_instruction_rva,
        7U);
    set_patch_bytes(
        output[1],
        base + center_width_immediate_rva,
        stock_center_width,
        sdk_center_width,
        base + center_width_instruction_rva,
        5U);
    set_patch_bytes(
        output[2],
        base + right_panel_x_immediate_rva,
        stock_right_panel_x,
        sdk_right_panel_x,
        base + right_panel_x_instruction_rva,
        5U);
    for (std::size_t index = 0; index < pet_training_x_immediate_rvas.size(); ++index) {
        const std::uintptr_t immediate = base + pet_training_x_immediate_rvas[index];
        set_patch_bytes(
            output[index + 3U],
            immediate,
            stock_pet_training_x,
            sdk_pet_training_x,
            immediate - 3U,
            5U);
    }
    return true;
}

[[nodiscard]] bool update_standard_info(bool enabled) noexcept {
    std::array<exact_byte_patch_spec, 13> specifications{};
    return build_standard_info_specs(specifications) &&
        hooking::update_exact_byte_patches(specifications, enabled);
}

} // namespace

bool update_static_feature_patch(ipc::feature_id feature, bool enabled) noexcept {
    if (feature == ipc::feature_id::upgrade_timing) {
        return update_upgrade_timing(enabled);
    }
    if (feature == ipc::feature_id::item_buff_slots) {
        return update_item_buff_slots(enabled);
    }
    if (feature == ipc::feature_id::fps_timing) {
        return update_fps_timing(enabled);
    }
    if (feature == ipc::feature_id::character_creation) {
        return update_character_creation(enabled);
    }
    if (feature == ipc::feature_id::crafting_sp_card) {
        return update_crafting_sp(enabled);
    }
    if (feature == ipc::feature_id::standard_info) {
        return update_standard_info(enabled);
    }
    return true;
}

void reset_static_feature_patches() noexcept {
    (void)update_upgrade_timing(false);
    (void)update_item_buff_slots(false);
    (void)update_fps_timing(false);
    (void)update_character_creation(false);
    (void)update_crafting_sp(false);
    (void)update_standard_info(false);
}

void reconcile_static_feature_patches() noexcept {
    if (feature_enabled(ipc::feature_id::fps_timing)) {
        (void)update_fps_timing(true);
    }
}

} // namespace arcane::agent
