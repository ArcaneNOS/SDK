#include "server_packet_features.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "packet_view.hpp"

namespace arcane::host {
namespace {

[[nodiscard]] bool header_from_text(std::string_view text, raid_list_header& header) noexcept {
    if (text == "rdlst") header = raid_list_header::standard;
    else if (text == "rdlsthd") header = raid_list_header::standard_hd;
    else if (text == "rdlstf") header = raid_list_header::family;
    else if (text == "rdlstfhd") header = raid_list_header::family_hd;
    else if (text == "rdlstsky") header = raid_list_header::sky;
    else if (text == "rdlstv") header = raid_list_header::variant;
    else if (text == "rdlstskyv") header = raid_list_header::sky_variant;
    else return false;
    return true;
}

[[nodiscard]] std::size_t header_capacity(raid_list_header header) noexcept {
    return header == raid_list_header::standard ||
        header == raid_list_header::standard_hd || header == raid_list_header::sky ? 15 : 40;
}

template <std::size_t Capacity>
[[nodiscard]] std::size_t split_dotted(
    std::string_view token,
    std::array<std::string_view, Capacity>& fields) noexcept {
    std::size_t count = 0;
    std::size_t begin = 0;
    while (begin <= token.size() && count < fields.size()) {
        const std::size_t end = token.find('.', begin);
        if (end == std::string_view::npos) {
            fields[count++] = token.substr(begin);
            break;
        }
        fields[count++] = token.substr(begin, end - begin);
        begin = end + 1;
        if (begin == token.size()) break;
    }
    return count;
}

template <typename Integer>
[[nodiscard]] bool integer(std::string_view text, Integer& output) noexcept {
    if (text.empty()) return false;
    Integer value{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) return false;
    output = value;
    return true;
}

[[nodiscard]] bool decode_entry(std::string_view token, raid_list_entry& entry) noexcept {
    std::array<std::string_view, 8> fields{};
    if (split_dotted(token, fields) < fields.size() ||
        !integer(fields[0], entry.minimum_level) ||
        !integer(fields[1], entry.maximum_level) ||
        !integer(fields[2], entry.visual_primary) ||
        !integer(fields[3], entry.visual_secondary) ||
        !entry.name.assign(fields[4]) ||
        !integer(fields[5], entry.visual_tertiary) ||
        !integer(fields[6], entry.raid_id) ||
        !integer(fields[7], entry.member_count)) return false;
    return true;
}

[[nodiscard]] bool decode_publish_entry(
    std::string_view token,
    raid_publish_entry& entry) noexcept {
    std::array<std::string_view, 10> fields{};
    if (split_dotted(token, fields) < fields.size() ||
        !integer(fields[0], entry.raid_type) ||
        !integer(fields[1], entry.minimum_level) ||
        !integer(fields[2], entry.maximum_level) ||
        !entry.leader_name.assign(fields[3]) ||
        !integer(fields[4], entry.leader_level) ||
        !integer(fields[5], entry.leader_morph) ||
        !integer(fields[6], entry.leader_class) ||
        !integer(fields[7], entry.leader_gender) ||
        !integer(fields[8], entry.member_count) ||
        !integer(fields[9], entry.leader_hero_level)) return false;
    return true;
}

} // namespace

void server_packet_features::dispatch_raid_list(std::string_view packet) noexcept {
    const packet_view view(packet);
    if (!view.valid()) return;
    raid_list_state next = raid_list_;

    if (view.header() == "rl") {
        if (view.size() < 2) return;
        raid_publish_page page{};
        if (!view.integer(1, page.page_type) ||
            view.size() - 2 > page.entries.size()) return;
        page.entry_count = view.size() - 2;
        for (std::size_t index = 0; index < page.entry_count; ++index) {
            if (!decode_publish_entry(view.token(index + 2), page.entries[index])) return;
        }
        std::size_t slot = next.publish_page_count;
        for (std::size_t index = 0; index < next.publish_page_count; ++index) {
            if (next.publish_pages[index].page_type == page.page_type) {
                slot = index;
                break;
            }
        }
        if (slot == next.publish_pages.size()) return;
        if (slot == next.publish_page_count) ++next.publish_page_count;
        next.publish_pages[slot] = page;
        next.active_page = slot;
        next.active_is_publish = true;
    } else {
        raid_list_page page{};
        if (!header_from_text(view.header(), page.header) || view.size() < 4 ||
            !view.integer(1, page.filter_start) || !view.integer(2, page.filter_end) ||
            !view.integer(3, page.raid_type)) return;
        const std::size_t count = view.size() - 4;
        if (count > header_capacity(page.header) || count > page.entries.size()) return;
        page.entry_count = count;
        for (std::size_t index = 0; index < count; ++index) {
            if (!decode_entry(view.token(index + 4), page.entries[index])) return;
            if (page.entries[index].raid_id == 0) {
                page.entries[index].raid_id =
                    9'000'000 + page.raid_type * 100 + static_cast<std::int32_t>(index);
            }
        }
        std::size_t slot = next.page_count;
        for (std::size_t index = 0; index < next.page_count; ++index) {
            if (next.pages[index].header == page.header &&
                next.pages[index].raid_type == page.raid_type) {
                slot = index;
                break;
            }
        }
        if (slot == next.pages.size()) return;
        if (slot == next.page_count) ++next.page_count;
        next.pages[slot] = page;
        next.active_page = slot;
        next.active_is_publish = false;
    }

    next.revision = raid_list_.revision + 1;
    raid_list_ = next;
}

} // namespace arcane::host
