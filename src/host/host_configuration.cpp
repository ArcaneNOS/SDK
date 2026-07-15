#include "host_configuration.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <limits>
#include <string>

#include <arcane/memory/unique_handle.hpp>

namespace arcane::host {
namespace {

constexpr std::size_t maximum_configuration_bytes = 64U * 1024U;

[[nodiscard]] std::string_view trim(std::string_view value) noexcept {
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front())) != 0) {
        value.remove_prefix(1);
    }
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())) != 0) {
        value.remove_suffix(1);
    }
    return value;
}

[[nodiscard]] std::string_view without_comment(std::string_view line) noexcept {
    bool quoted = false;
    for (std::size_t index = 0; index < line.size(); ++index) {
        if (line[index] == '"') {
            quoted = !quoted;
        } else if (line[index] == '#' && !quoted) {
            return line.substr(0, index);
        }
    }
    return line;
}

[[nodiscard]] bool parse_bool(std::string_view value, bool& output) noexcept {
    value = trim(value);
    if (value == "true") {
        output = true;
        return true;
    }
    if (value == "false") {
        output = false;
        return true;
    }
    return false;
}

[[nodiscard]] bool parse_u64(std::string_view value, std::uint64_t& output) noexcept {
    value = trim(value);
    if (value.empty()) {
        return false;
    }
    const auto result = std::from_chars(value.data(), value.data() + value.size(), output);
    return result.ec == std::errc{} && result.ptr == value.data() + value.size();
}

void set_section_enabled(
    host_configuration& output,
    std::string_view section,
    bool enabled) noexcept {
    using ipc::feature_id;
    struct mapping final {
        std::string_view section;
        feature_id feature;
    };
    constexpr std::array mappings{
        mapping{"features.character", feature_id::character_customization},
        mapping{"features.connection", feature_id::connection_state},
        mapping{"features.discord", feature_id::discord_presence},
        mapping{"features.map", feature_id::map_color},
        mapping{"features.game_file", feature_id::game_file_catalog},
        mapping{"features.battle_pass", feature_id::battle_pass},
        mapping{"features.community_quests", feature_id::community_quests},
        mapping{"features.packet", feature_id::packet_bridge},
        mapping{"features.raid_list", feature_id::raid_list},
        mapping{"features.raid_box_drop", feature_id::raid_box_drop},
        mapping{"features.ui", feature_id::standard_info},
        mapping{"addons.ranked_widget", feature_id::role_rank_icons},
        mapping{"addons.motion_emote", feature_id::motion_emotes},
    };
    for (const mapping& entry : mappings) {
        if (entry.section == section) {
            output.set_enabled(entry.feature, enabled);
            break;
        }
    }

    if (section == "features.map") {
        output.set_enabled(feature_id::minimap_layout, enabled);
    } else if (section == "features.character") {
        output.set_enabled(feature_id::dragon_fairy, enabled);
    } else if (section == "addons.ranked_widget") {
        output.set_enabled(feature_id::reputation_icons, enabled);
    } else if (section == "features.ui") {
        output.set_enabled(feature_id::upgrade_timing, enabled);
        output.set_enabled(feature_id::upgrade_booster, enabled);
        output.set_enabled(feature_id::item_buff_slots, enabled);
        output.set_enabled(feature_id::companion_skill_bar, enabled);
        output.set_enabled(feature_id::ancelloan_skill_bar, enabled);
        output.set_enabled(feature_id::title_favorite, enabled);
        output.set_enabled(feature_id::fps_timing, enabled);
        output.set_enabled(feature_id::character_creation, enabled);
        output.set_enabled(feature_id::sp_perfection_limited, enabled);
        output.set_enabled(feature_id::crafting_sp_card, enabled);
        output.set_enabled(feature_id::postbox_bulk_delete, enabled);
        output.set_enabled(feature_id::inventory_search, enabled);
    }
}

void set_specialized_toggle(
    host_configuration& output,
    std::string_view section,
    std::string_view key,
    bool enabled) noexcept {
    using ipc::feature_id;
    if (section == "features.character" && key == "role_name_override_enabled") {
        output.set_enabled(feature_id::role_name_color, enabled);
    } else if (section == "features.character" && key == "wing_override_enabled") {
        output.set_enabled(feature_id::wing_override, enabled);
    } else if (section == "features.ui" && key == "standard_info_resize_enabled") {
        output.set_enabled(feature_id::standard_info, enabled);
    } else if (section == "features.ui" && key == "upgrade_bar_timing_enabled") {
        output.set_enabled(feature_id::upgrade_timing, enabled);
    } else if (section == "features.ui" && key == "upgrade_booster_enabled") {
        output.set_enabled(feature_id::upgrade_booster, enabled);
    } else if (section == "features.ui" && key == "companion_skill_bar_merge_enabled") {
        output.set_enabled(feature_id::companion_skill_bar, enabled);
    } else if (section == "features.ui" && key == "title_favorite_enabled") {
        output.set_enabled(feature_id::title_favorite, enabled);
    } else if (section == "features.ui" && key == "fps_unlock_enabled") {
        output.set_enabled(feature_id::fps_timing, enabled);
    } else if (section == "features.ui" && key == "character_creation_enabled") {
        output.set_enabled(feature_id::character_creation, enabled);
    } else if (section == "features.ui" && key == "sp_perfection_limited_enabled") {
        output.set_enabled(feature_id::sp_perfection_limited, enabled);
    } else if (section == "features.ui" && key == "crafting_sp_card_enabled") {
        output.set_enabled(feature_id::crafting_sp_card, enabled);
    } else if (section == "features.ui" && key == "postbox_bulk_delete_enabled") {
        output.set_enabled(feature_id::postbox_bulk_delete, enabled);
    } else if (section == "features.ui" && key == "inventory_search_enabled") {
        output.set_enabled(feature_id::inventory_search, enabled);
    }
}

} // namespace

host_configuration::host_configuration() noexcept {
    enabled_.fill(true);
    enabled_[0] = false;
}

bool host_configuration::load_or_default(
    std::wstring_view path,
    host_configuration& output) noexcept {
    output = host_configuration{};
    if (path.empty()) {
        return true;
    }

    const std::wstring path_copy(path);
    memory::unique_handle file(::CreateFileW(
        path_copy.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (!file) {
        return ::GetLastError() == ERROR_FILE_NOT_FOUND ||
            ::GetLastError() == ERROR_PATH_NOT_FOUND;
    }

    LARGE_INTEGER length{};
    if (::GetFileSizeEx(file.get(), &length) == FALSE || length.QuadPart < 0 ||
        length.QuadPart > static_cast<LONGLONG>(maximum_configuration_bytes)) {
        return false;
    }

    std::array<char, maximum_configuration_bytes> bytes{};
    DWORD read = 0;
    const DWORD requested = static_cast<DWORD>(length.QuadPart);
    if ((requested != 0 && ::ReadFile(file.get(), bytes.data(), requested, &read, nullptr) == FALSE) ||
        read != requested) {
        return false;
    }
    return parse_configuration_text(std::string_view(bytes.data(), read), output);
}

bool host_configuration::enabled(ipc::feature_id feature) const noexcept {
    const std::size_t index = static_cast<std::size_t>(feature);
    return index < enabled_.size() && enabled_[index];
}

void host_configuration::set_enabled(ipc::feature_id feature, bool enabled) noexcept {
    const std::size_t index = static_cast<std::size_t>(feature);
    if (index != 0 && index < enabled_.size()) {
        enabled_[index] = enabled;
    }
}

bool parse_configuration_text(
    std::string_view text,
    host_configuration& output) noexcept {
    if (text.size() > maximum_configuration_bytes) {
        return false;
    }

    std::string_view section;
    std::size_t position = 0;
    while (position < text.size()) {
        const std::size_t next = text.find('\n', position);
        std::string_view line = text.substr(
            position,
            next == std::string_view::npos ? text.size() - position : next - position);
        position = next == std::string_view::npos ? text.size() : next + 1;
        line = trim(without_comment(line));
        if (line.empty()) {
            continue;
        }
        if (line.front() == '[') {
            if (line.size() < 3 || line.back() != ']') {
                return false;
            }
            section = trim(line.substr(1, line.size() - 2));
            if (section.empty()) {
                return false;
            }
            continue;
        }

        const std::size_t separator = line.find('=');
        if (separator == std::string_view::npos) {
            return false;
        }
        const std::string_view key = trim(line.substr(0, separator));
        const std::string_view value = trim(line.substr(separator + 1));
        if (key.empty() || value.empty()) {
            return false;
        }

        if (key == "enabled" &&
            (section.starts_with("features.") || section.starts_with("addons."))) {
            bool parsed = false;
            if (!parse_bool(value, parsed)) {
                return false;
            }
            set_section_enabled(output, section, parsed);
        } else if (key.ends_with("_enabled") &&
                   (section == "features.character" || section == "features.ui")) {
            bool parsed = false;
            if (!parse_bool(value, parsed)) {
                return false;
            }
            set_specialized_toggle(output, section, key, parsed);
        } else if (section == "features.discord" && key == "application_id") {
            if (!parse_u64(value, output.discord_application_id_)) {
                return false;
            }
        }
    }
    return true;
}

} // namespace arcane::host
