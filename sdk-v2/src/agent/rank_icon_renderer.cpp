#include "rank_icon_renderer.hpp"

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include <arcane/contracts/rank_icon_contract.hpp>

#include "feature_gate.hpp"
#include "state_snapshot.hpp"

namespace arcane::agent {
namespace {

struct icon_dimensions final {
    std::uint16_t width;
    std::uint16_t height;
};

[[nodiscard]] std::uint32_t pack_point(
    std::uintptr_t base,
    std::int16_t x,
    std::int16_t y) noexcept {
    const std::uintptr_t function = base + contracts::rank_icon::pack_point_rva;
    std::uint32_t packed = 0;
    __asm {
        movsx eax, x
        movsx edx, y
        mov ecx, function
        call ecx
        mov packed, eax
    }
    return packed;
}

[[nodiscard]] const icon_dimensions* dimensions(void* icon) noexcept {
    if (icon == nullptr) {
        return nullptr;
    }
    const icon_dimensions* value = nullptr;
    __asm {
        push esi
        mov eax, icon
        xor ecx, ecx
        xor edx, edx
        mov esi, [eax]
        call dword ptr [esi + 0x28]
        mov value, eax
        pop esi
    }
    return value;
}

void draw_unscaled(void* icon, std::uint32_t packed) noexcept {
    __asm {
        push edi
        mov eax, icon
        mov edx, packed
        mov cl, 0xFF
        mov edi, [eax]
        call dword ptr [edi + 0x14]
        pop edi
    }
}

void draw_scaled(
    std::uintptr_t base,
    void* icon,
    std::uint32_t packed,
    float scale_x,
    float scale_y) noexcept {
    const std::uintptr_t build_transform =
        base + contracts::rank_icon::build_scaled_transform_rva;
    const std::uintptr_t draw = base + contracts::rank_icon::draw_scaled_icon_rva;
    std::array<std::byte, 0x3C> transform{};
    std::uint32_t scale_x_bits = 0;
    std::uint32_t scale_y_bits = 0;
    std::memcpy(&scale_x_bits, &scale_x, sizeof(scale_x_bits));
    std::memcpy(&scale_y_bits, &scale_y, sizeof(scale_y_bits));
    void* transform_data = transform.data();

    __asm {
        push ebx
        push 0xFF
        push packed
        push scale_x_bits
        push scale_y_bits
        mov eax, transform_data
        mov ebx, build_transform
        call ebx
        mov ecx, transform_data
        mov eax, icon
        pop edx
        mov ebx, draw
        call ebx
        pop ebx
    }
}

void setup_tint(
    std::uintptr_t base,
    void* icon,
    std::uint32_t tint) noexcept {
    const std::uintptr_t function = base + contracts::rank_icon::setup_icon_sheet_rva;
    __asm {
        mov eax, icon
        mov edx, tint
        mov ecx, function
        call ecx
    }
}

[[nodiscard]] bool has_stock_reputation_flags(const std::byte* player) noexcept {
    for (std::size_t index = 0; index < contracts::rank_icon::reputation_flags_size; ++index) {
        if (player[contracts::rank_icon::reputation_flags_offset + index] != std::byte{}) {
            return true;
        }
    }
    return false;
}

} // namespace

void draw_rank_icon(
    std::uintptr_t layout,
    std::uintptr_t player,
    bool role_renderer_fallback) noexcept {
    const ipc::feature_id capability = role_renderer_fallback
        ? ipc::feature_id::role_rank_icons
        : ipc::feature_id::reputation_icons;
    if (!feature_enabled(capability) || layout == 0 || player == 0) {
        return;
    }

    std::uint16_t* image_slot = nullptr;
    std::uint16_t previous_image = 0;
    bool image_changed = false;
    __try {
        const auto* player_bytes = reinterpret_cast<const std::byte*>(player);
        if (player_bytes[contracts::rank_icon::entity_type_offset] !=
            static_cast<std::byte>(contracts::rank_icon::player_entity_type)) {
            return;
        }
        if (role_renderer_fallback && has_stock_reputation_flags(player_bytes)) {
            return;
        }

        std::int32_t character_id = 0;
        std::memcpy(
            &character_id, player_bytes + contracts::rank_icon::character_id_offset,
            sizeof(character_id));
        const std::uint16_t image_id = rank_icon_for(character_id);
        if (image_id == 0) {
            return;
        }

        const auto* layout_bytes = reinterpret_cast<const std::byte*>(layout);
        std::uint16_t width = 0;
        std::uint16_t height = 0;
        std::memcpy(&width, layout_bytes + contracts::rank_icon::layout_width_offset, sizeof(width));
        std::memcpy(
            &height, layout_bytes + contracts::rank_icon::layout_height_offset, sizeof(height));
        if (width == 0 || height == 0) {
            return;
        }

        const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
        if (base == 0) {
            return;
        }
        const std::uint32_t renderer_rva = role_renderer_fallback
            ? contracts::rank_icon::role_renderer_storage_rva
            : contracts::rank_icon::reputation_renderer_storage_rva;
        const std::size_t renderer_slot = role_renderer_fallback
            ? 0 : contracts::rank_icon::reputation_renderer_slot;
        const std::uintptr_t renderer_storage =
            *reinterpret_cast<const std::uintptr_t*>(base + renderer_rva);
        if (renderer_storage == 0) {
            return;
        }
        void* icon = *reinterpret_cast<void* const*>(renderer_storage + renderer_slot);
        if (icon == nullptr) {
            return;
        }

        image_slot = reinterpret_cast<std::uint16_t*>(
            reinterpret_cast<std::uintptr_t>(icon) +
            contracts::rank_icon::loaded_icon_image_id_offset);
        previous_image = *image_slot;
        *image_slot = image_id;
        image_changed = true;

        const std::uint32_t tint =
            *reinterpret_cast<const std::uint32_t*>(base + contracts::rank_icon::icon_tint_rva);
        if (tint != 0) {
            setup_tint(base, icon, tint);
        }

        const auto center_x = static_cast<std::int16_t>(
            static_cast<int>(width) / 2 - (static_cast<int>(width) + 1));
        const auto center_y = static_cast<std::int16_t>(static_cast<int>(height) / 2);
        const std::uint32_t point = pack_point(base, center_x, center_y);
        const icon_dimensions* icon_size = dimensions(icon);
        if (icon_size != nullptr && icon_size->width != 0 && icon_size->height != 0) {
            const float scale_x = static_cast<float>(width) / icon_size->width;
            const float scale_y = static_cast<float>(height) / icon_size->height;
            draw_scaled(base, icon, point, scale_x, scale_y);
        } else {
            draw_unscaled(icon, point);
        }
        *image_slot = previous_image;
        image_changed = false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (image_changed && image_slot != nullptr) {
            __try {
                *image_slot = previous_image;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
        }
    }
}

} // namespace arcane::agent
