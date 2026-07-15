#include "postbox_parcel_protocol.hpp"

#include <charconv>
#include <cstring>
#include <system_error>

#include <arcane/contracts/postbox_bulk_delete_contract.hpp>

namespace arcane::agent {
namespace {

[[nodiscard]] bool next_token(
    std::string_view& remaining,
    std::string_view& token) noexcept {
    while (!remaining.empty() && remaining.front() == ' ') {
        remaining.remove_prefix(1);
    }
    if (remaining.empty()) {
        token = {};
        return false;
    }
    const std::size_t separator = remaining.find(' ');
    token = remaining.substr(0, separator);
    remaining = separator == std::string_view::npos
        ? std::string_view{}
        : remaining.substr(separator + 1U);
    return !token.empty();
}

[[nodiscard]] bool parse_u32(
    std::string_view token,
    std::uint32_t& output) noexcept {
    output = 0;
    if (token.empty()) {
        return false;
    }
    const auto result = std::from_chars(
        token.data(), token.data() + token.size(), output);
    return result.ec == std::errc{} && result.ptr == token.data() + token.size();
}

} // namespace

bool parse_parcel_update(
    std::string_view packet,
    parcel_update& output) noexcept {
    output = {};
    std::string_view command{};
    std::string_view type_token{};
    std::string_view box_token{};
    std::string_view slot_token{};
    if (!next_token(packet, command) || command != "parcel" ||
        !next_token(packet, type_token) || !next_token(packet, box_token) ||
        !next_token(packet, slot_token)) {
        return false;
    }

    std::uint32_t type = 0;
    std::uint32_t box = 0;
    std::uint32_t slot = 0;
    if (!parse_u32(type_token, type) || !parse_u32(box_token, box) ||
        !parse_u32(slot_token, slot) || box != 1U ||
        slot >= contracts::postbox_bulk_delete::maximum_visible_parcels) {
        return false;
    }

    if (type == 1U) {
        output = {parcel_update_kind::present, static_cast<std::uint8_t>(slot)};
        return true;
    }
    if (type == 2U || type == 7U) {
        output = {parcel_update_kind::removed, static_cast<std::uint8_t>(slot)};
        return true;
    }
    return false;
}

bool format_parcel_delete_packet(
    std::uint8_t slot,
    std::array<char, 16>& output,
    std::size_t& size) noexcept {
    output.fill('\0');
    size = 0;
    if (slot >= contracts::postbox_bulk_delete::maximum_visible_parcels) {
        return false;
    }
    constexpr std::string_view prefix = "pcl 5 ";
    std::memcpy(output.data(), prefix.data(), prefix.size());
    const auto result = std::to_chars(
        output.data() + prefix.size(), output.data() + output.size(), slot);
    if (result.ec != std::errc{}) {
        return false;
    }
    size = static_cast<std::size_t>(result.ptr - output.data());
    return true;
}

} // namespace arcane::agent
