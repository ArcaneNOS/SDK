#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace arcane::agent {

enum class parcel_update_kind : std::uint8_t {
    none = 0,
    present,
    removed,
};

struct parcel_update final {
    parcel_update_kind kind = parcel_update_kind::none;
    std::uint8_t slot = 0;
};

[[nodiscard]] bool parse_parcel_update(
    std::string_view packet,
    parcel_update& output) noexcept;

[[nodiscard]] bool format_parcel_delete_packet(
    std::uint8_t slot,
    std::array<char, 16>& output,
    std::size_t& size) noexcept;

} // namespace arcane::agent
