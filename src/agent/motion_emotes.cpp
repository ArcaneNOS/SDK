#include "motion_emotes.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <cwctype>
#include <limits>
#include <string_view>

#include <arcane/ipc/protocol.hpp>

#include "client_packet_sender.hpp"
#include "feature_gate.hpp"
#include "native_state_sampler.hpp"

namespace arcane::agent {
namespace {

struct motion_binding final {
    std::int32_t entry_id = 0;
    std::int32_t motion_id = 0;
    std::uint16_t key_code = 0;
    std::uint8_t modifiers = 0;
};

constexpr std::size_t maximum_bindings = 16;
std::array<motion_binding, maximum_bindings> bindings{};
std::size_t binding_count = 0;

[[nodiscard]] std::wstring_view trim(std::wstring_view value) noexcept {
    while (!value.empty() && std::iswspace(value.front()) != 0) {
        value.remove_prefix(1);
    }
    while (!value.empty() && std::iswspace(value.back()) != 0) {
        value.remove_suffix(1);
    }
    return value;
}

[[nodiscard]] bool equal_ignore_case(
    std::wstring_view left,
    std::wstring_view right) noexcept {
    if (left.size() != right.size()) {
        return false;
    }
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (std::towupper(left[index]) != std::towupper(right[index])) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool parse_i32(std::wstring_view value, std::int32_t& output) noexcept {
    value = trim(value);
    if (value.empty()) {
        return false;
    }
    bool negative = false;
    std::size_t index = 0;
    if (value.front() == L'-') {
        negative = true;
        index = 1;
    } else if (value.front() == L'+') {
        index = 1;
    }
    if (index == value.size()) {
        return false;
    }
    std::int64_t parsed = 0;
    for (; index < value.size(); ++index) {
        if (value[index] < L'0' || value[index] > L'9') {
            return false;
        }
        parsed = parsed * 10 + (value[index] - L'0');
        if (parsed > 2'147'483'648LL) {
            return false;
        }
    }
    parsed = negative ? -parsed : parsed;
    if (parsed < std::numeric_limits<std::int32_t>::min() ||
        parsed > std::numeric_limits<std::int32_t>::max()) {
        return false;
    }
    output = static_cast<std::int32_t>(parsed);
    return true;
}

[[nodiscard]] bool parse_key_code(
    std::wstring_view token,
    std::uint16_t& key_code) noexcept {
    token = trim(token);
    if (token.size() == 1) {
        const wchar_t value = std::towupper(token.front());
        if ((value >= L'0' && value <= L'9') || (value >= L'A' && value <= L'Z')) {
            key_code = static_cast<std::uint16_t>(value);
            return true;
        }
        if (value == L',') {
            key_code = VK_OEM_COMMA;
            return true;
        }
        if (value == L'-') {
            key_code = VK_OEM_MINUS;
            return true;
        }
    }
    struct named_key final {
        std::wstring_view name;
        std::uint16_t code;
    };
    constexpr std::array named{
        named_key{L"ENTER", VK_RETURN}, named_key{L"TAB", VK_TAB},
        named_key{L"SPACE", VK_SPACE}, named_key{L"ESC", VK_ESCAPE},
    };
    for (const named_key& key : named) {
        if (equal_ignore_case(token, key.name)) {
            key_code = key.code;
            return true;
        }
    }
    if (token.size() >= 2 && (token.front() == L'F' || token.front() == L'f')) {
        std::int32_t index = 0;
        if (parse_i32(token.substr(1), index) && index >= 1 && index <= 12) {
            key_code = static_cast<std::uint16_t>(VK_F1 + index - 1);
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool parse_hotkey(
    std::wstring_view value,
    std::uint16_t& key_code,
    std::uint8_t& modifiers) noexcept {
    modifiers = 0;
    std::wstring_view key_token{};
    std::size_t cursor = 0;
    while (cursor <= value.size()) {
        const std::size_t separator = value.find(L'+', cursor);
        const std::wstring_view token = trim(value.substr(
            cursor, separator == std::wstring_view::npos ? value.size() - cursor : separator - cursor));
        if (token.empty()) {
            return false;
        }
        if (separator == std::wstring_view::npos) {
            key_token = token;
            break;
        }
        if (equal_ignore_case(token, L"SHIFT")) {
            modifiers |= 0x01U;
        } else if (equal_ignore_case(token, L"ALT")) {
            modifiers |= 0x02U;
        } else if (equal_ignore_case(token, L"CTRL") ||
                   equal_ignore_case(token, L"CONTROL")) {
            modifiers |= 0x04U;
        } else {
            return false;
        }
        cursor = separator + 1U;
    }
    return !key_token.empty() && parse_key_code(key_token, key_code);
}

[[nodiscard]] bool parse_row(std::wstring_view row, motion_binding& output) noexcept {
    const std::size_t equals = row.find(L'=');
    if (equals == std::wstring_view::npos ||
        !parse_i32(row.substr(0, equals), output.entry_id) || output.entry_id <= 0) {
        return false;
    }
    std::wstring_view value = row.substr(equals + 1U);
    std::array<std::wstring_view, 5> fields{};
    for (std::size_t index = 0; index < fields.size(); ++index) {
        const std::size_t comma = value.find(L',');
        if (index + 1U != fields.size() && comma == std::wstring_view::npos) {
            return false;
        }
        fields[index] = trim(value.substr(
            0, comma == std::wstring_view::npos ? value.size() : comma));
        value = comma == std::wstring_view::npos ? std::wstring_view{} : value.substr(comma + 1U);
    }
    return parse_i32(fields[0], output.motion_id) && output.motion_id > 0 &&
        parse_hotkey(fields[4], output.key_code, output.modifiers);
}

[[nodiscard]] bool build_config_path(
    HMODULE module,
    std::array<wchar_t, 32'768>& output) noexcept {
    const DWORD written = ::GetModuleFileNameW(
        module, output.data(), static_cast<DWORD>(output.size()));
    if (written == 0 || written >= output.size() - 1U) {
        return false;
    }
    std::size_t directory_end = written;
    while (directory_end != 0 && output[directory_end - 1U] != L'\\' &&
           output[directory_end - 1U] != L'/') {
        --directory_end;
    }
    constexpr std::wstring_view filename = L"MotionEmoteConfig.ini";
    if (directory_end == 0 || directory_end + filename.size() + 1U > output.size()) {
        return false;
    }
    std::copy(filename.begin(), filename.end(), output.begin() + directory_end);
    output[directory_end + filename.size()] = L'\0';
    return true;
}

[[nodiscard]] std::uint8_t live_modifiers() noexcept {
    std::uint8_t result = 0;
    result |= (::GetKeyState(VK_SHIFT) & 0x8000) != 0 ? 0x01U : 0U;
    result |= (::GetKeyState(VK_MENU) & 0x8000) != 0 ? 0x02U : 0U;
    result |= (::GetKeyState(VK_CONTROL) & 0x8000) != 0 ? 0x04U : 0U;
    return result;
}

[[nodiscard]] bool format_motion_packet(
    std::array<char, 64>& output,
    std::int32_t character_id,
    std::int32_t motion_id,
    std::size_t& size) noexcept {
    constexpr std::string_view prefix = "guri 10 0 ";
    std::copy(prefix.begin(), prefix.end(), output.begin());
    char* cursor = output.data() + prefix.size();
    char* const end = output.data() + output.size();
    const auto character = std::to_chars(cursor, end, character_id);
    if (character.ec != std::errc{} || character.ptr == end) {
        return false;
    }
    cursor = character.ptr;
    *cursor++ = ' ';
    const auto motion = std::to_chars(cursor, end, motion_id);
    if (motion.ec != std::errc{}) {
        return false;
    }
    size = static_cast<std::size_t>(motion.ptr - output.data());
    return size != 0 && size <= output.size();
}

} // namespace

bool initialize_motion_emotes(HMODULE module) noexcept {
    binding_count = 0;
    bindings.fill(motion_binding{});
    std::array<wchar_t, 32'768> path{};
    std::array<wchar_t, 32'768> section{};
    if (!build_config_path(module, path)) {
        return true;
    }
    const DWORD written = ::GetPrivateProfileSectionW(
        L"Emotes", section.data(), static_cast<DWORD>(section.size()), path.data());
    if (written == 0) {
        return true;
    }
    if (written >= section.size() - 2U) {
        return false;
    }

    const wchar_t* row = section.data();
    while (*row != L'\0' && binding_count < bindings.size()) {
        const std::size_t length = std::wcslen(row);
        motion_binding candidate{};
        if (parse_row(std::wstring_view(row, length), candidate)) {
            const bool duplicate = std::any_of(
                bindings.begin(), bindings.begin() + binding_count,
                [&candidate](const motion_binding& existing) noexcept {
                    return existing.entry_id == candidate.entry_id ||
                        (existing.key_code == candidate.key_code &&
                         existing.modifiers == candidate.modifiers);
                });
            if (!duplicate) {
                bindings[binding_count++] = candidate;
            }
        }
        row += length + 1U;
    }
    return true;
}

bool handle_motion_emote_message(const MSG& message) noexcept {
    if (!feature_enabled(ipc::feature_id::motion_emotes) ||
        (message.message != WM_KEYDOWN && message.message != WM_SYSKEYDOWN) ||
        (message.lParam & (1LL << 30)) != 0 || message.wParam > 0xFFFFU) {
        return false;
    }
    const std::uint16_t key_code = static_cast<std::uint16_t>(message.wParam);
    const std::uint8_t modifiers = live_modifiers();
    for (std::size_t index = 0; index < binding_count; ++index) {
        const motion_binding& binding = bindings[index];
        if (binding.key_code != key_code || binding.modifiers != modifiers) {
            continue;
        }
        const std::int32_t character_id = current_player_character_id();
        if (character_id > 0) {
            std::array<char, 64> packet{};
            std::size_t size = 0;
            if (format_motion_packet(packet, character_id, binding.motion_id, size)) {
                (void)send_client_packet(packet.data(), size);
            }
        }
        return true;
    }
    return false;
}

} // namespace arcane::agent
