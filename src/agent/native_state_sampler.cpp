#include "native_state_sampler.hpp"

#include <Windows.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

#include <arcane/contracts/native_state_contract.hpp>

#include "agent_runtime.hpp"
#include "feature_gate.hpp"
#include "native_memory.hpp"

namespace arcane::agent {
namespace {

alignas(4) volatile LONG native_state_contract = 0;

[[nodiscard]] bool absolute_operand_matches(
    std::uintptr_t instruction,
    std::size_t operand_offset,
    std::uintptr_t expected) noexcept {
    if (!native_memory::has_access(
            instruction,
            operand_offset + sizeof(std::uint32_t),
            false,
            true) || expected > std::numeric_limits<std::uint32_t>::max()) {
        return false;
    }
    std::uint32_t operand = 0;
    __try {
        std::memcpy(
            &operand,
            reinterpret_cast<const void*>(instruction + operand_offset),
            sizeof(operand));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return operand == static_cast<std::uint32_t>(expected);
}

[[nodiscard]] bool verify_contract(std::uintptr_t base) noexcept {
    const LONG state = ::InterlockedCompareExchange(&native_state_contract, 0, 0);
    if (state != 0) {
        return state == 1;
    }
    if (base == 0 || base > std::numeric_limits<std::uint32_t>::max()) {
        return false;
    }

    const std::uintptr_t fog = base + contracts::native_state::fog_reference_rva;
    const std::uintptr_t object = base + contracts::native_state::object_reference_rva;
    const std::uintptr_t channel = base + contracts::native_state::channel_reference_rva;
    const std::uintptr_t player_load =
        base + contracts::native_state::player_class_load_rva;
    const std::uintptr_t player_store = base + contracts::native_state::player_store_rva;
    bool valid = false;
    std::uintptr_t player_vtable = 0;
    __try {
        valid =
            *reinterpret_cast<const std::uint8_t*>(fog) == 0xA1U &&
            absolute_operand_matches(fog, 1, base + contracts::native_state::fog_global_rva) &&
            *reinterpret_cast<const std::uint8_t*>(object) == 0xA1U &&
            absolute_operand_matches(
                object, 1, base + contracts::native_state::object_global_rva) &&
            *reinterpret_cast<const std::uint8_t*>(channel) == 0x8BU &&
            *reinterpret_cast<const std::uint8_t*>(channel + 1) == 0x15U &&
            absolute_operand_matches(
                channel, 2, base + contracts::native_state::channel_global_rva) &&
            *reinterpret_cast<const std::uint8_t*>(player_load) == 0xA1U &&
            absolute_operand_matches(
                player_load,
                1,
                base + contracts::native_state::player_class_reference_rva) &&
            *reinterpret_cast<const std::uint8_t*>(player_store) == 0xA3U &&
            absolute_operand_matches(
                player_store,
                1,
                base + contracts::native_state::player_global_rva) &&
            native_memory::read_pointer(
                base + contracts::native_state::player_class_reference_rva,
                player_vtable) &&
            player_vtable == base + contracts::native_state::player_vtable_rva;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        valid = false;
    }
    ::InterlockedExchange(&native_state_contract, valid ? 1 : -1);
    return valid;
}

[[nodiscard]] bool finite_map_values(const state::wire::map_color_sample& sample) noexcept {
    for (float value : sample.fog_intensity) {
        if (!std::isfinite(value)) return false;
    }
    for (float value : sample.object_rgb) {
        if (!std::isfinite(value)) return false;
    }
    for (float value : sample.object_rgb_delta) {
        if (!std::isfinite(value)) return false;
    }
    return true;
}

[[nodiscard]] state::wire::map_color_sample read_map(std::uintptr_t base) noexcept {
    state::wire::map_color_sample result{};
    std::uintptr_t fog = 0;
    if (native_memory::read_pointer(base + contracts::native_state::fog_global_rva, fog) &&
        native_memory::has_access(fog, 0x10U, false)) {
        __try {
            const auto blue = *reinterpret_cast<const std::uint8_t*>(
                fog + contracts::native_state::fog_blue_offset);
            const auto green = *reinterpret_cast<const std::uint8_t*>(
                fog + contracts::native_state::fog_green_offset);
            const auto red = *reinterpret_cast<const std::uint8_t*>(
                fog + contracts::native_state::fog_red_offset);
            result.fog_rgb = (static_cast<std::uint32_t>(red) << 16U) |
                (static_cast<std::uint32_t>(green) << 8U) | blue;
            std::memcpy(
                &result.fog_intensity[0],
                reinterpret_cast<const void*>(
                    fog + contracts::native_state::fog_intensity_one_offset),
                sizeof(float));
            std::memcpy(
                &result.fog_intensity[1],
                reinterpret_cast<const void*>(
                    fog + contracts::native_state::fog_intensity_two_offset),
                sizeof(float));
            if (std::isfinite(result.fog_intensity[0]) &&
                std::isfinite(result.fog_intensity[1])) {
                result.flags |= state::wire::map_has_fog;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            result = {};
        }
    }

    std::uintptr_t object = 0;
    if (native_memory::read_pointer(base + contracts::native_state::object_global_rva, object) &&
        native_memory::has_access(object, 0x30U, false)) {
        __try {
            std::memcpy(
                result.object_rgb.data(),
                reinterpret_cast<const void*>(
                    object + contracts::native_state::object_red_offset),
                sizeof(result.object_rgb));
            std::memcpy(
                result.object_rgb_delta.data(),
                reinterpret_cast<const void*>(
                    object + contracts::native_state::object_red_delta_offset),
                sizeof(result.object_rgb_delta));
            if (finite_map_values(result)) {
                result.flags |= state::wire::map_has_object;
            } else {
                result.object_rgb = {};
                result.object_rgb_delta = {};
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            result.object_rgb = {};
            result.object_rgb_delta = {};
        }
    }
    return result;
}

[[nodiscard]] state::wire::connection_channel_sample read_connection(
    std::uintptr_t base) noexcept {
    state::wire::connection_channel_sample result{};
    std::uintptr_t packed_address = 0;
    if (!native_memory::read_pointer(
            base + contracts::native_state::channel_global_rva,
            packed_address) ||
        !native_memory::has_access(packed_address, sizeof(std::uint32_t), false)) {
        return result;
    }
    std::uint32_t packed = 0;
    __try {
        std::memcpy(
            &packed,
            reinterpret_cast<const void*>(packed_address),
            sizeof(packed));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return result;
    }
    result.flags = state::wire::connection_has_channel;
    result.server = static_cast<std::uint16_t>(packed & 0xFFU);
    result.channel = static_cast<std::uint16_t>((packed >> 16U) & 0xFFU);
    return result;
}

[[nodiscard]] state::wire::player_character_sample read_player(
    std::uintptr_t base) noexcept {
    state::wire::player_character_sample result{};
    std::uintptr_t instance = 0;
    std::uintptr_t vtable = 0;
    if (!native_memory::read_pointer(
            base + contracts::native_state::player_global_rva,
            instance) ||
        !native_memory::read_pointer(instance, vtable) ||
        vtable != base + contracts::native_state::player_vtable_rva) {
        return result;
    }
    if (!native_memory::has_access(
            instance,
            contracts::native_state::player_manager_size,
            false)) {
        return result;
    }
    std::int32_t character_id = 0;
    __try {
        std::memcpy(
            &character_id,
            reinterpret_cast<const void*>(
                instance + contracts::native_state::player_character_id_offset),
            sizeof(character_id));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return result;
    }
    if (character_id > 0) {
        result.flags = state::wire::player_has_character;
        result.character_id = character_id;
    }
    return result;
}

template <typename Sample>
void publish_if_changed(
    agent_runtime& runtime,
    ipc::feature_id feature,
    const Sample& sample,
    Sample& previous,
    bool& published) noexcept {
    if (published && std::memcmp(&sample, &previous, sizeof(sample)) == 0) {
        return;
    }
    if (runtime.emit_state_sample(feature, &sample, sizeof(sample))) {
        previous = sample;
        published = true;
    }
}

} // namespace

void native_state_sampler::reset() noexcept {
    last_map_ = {};
    last_connection_ = {};
    last_player_ = {};
    map_published_ = false;
    connection_published_ = false;
    player_published_ = false;
}

void native_state_sampler::sample(agent_runtime& runtime) noexcept {
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (!verify_contract(base)) {
        return;
    }

    if (feature_enabled(ipc::feature_id::map_color)) {
        const state::wire::map_color_sample sample = read_map(base);
        publish_if_changed(
            runtime,
            ipc::feature_id::map_color,
            sample,
            last_map_,
            map_published_);
    }
    if (feature_enabled(ipc::feature_id::connection_state)) {
        const state::wire::connection_channel_sample sample = read_connection(base);
        publish_if_changed(
            runtime,
            ipc::feature_id::connection_state,
            sample,
            last_connection_,
            connection_published_);
    }
    if (feature_enabled(ipc::feature_id::character_customization)) {
        const state::wire::player_character_sample sample = read_player(base);
        publish_if_changed(
            runtime,
            ipc::feature_id::character_customization,
            sample,
            last_player_,
            player_published_);
    }
}

std::int32_t current_player_character_id() noexcept {
    const std::uintptr_t base =
        reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (!verify_contract(base)) {
        return 0;
    }
    const state::wire::player_character_sample sample = read_player(base);
    return (sample.flags & state::wire::player_has_character) != 0 ? sample.character_id : 0;
}

} // namespace arcane::agent
