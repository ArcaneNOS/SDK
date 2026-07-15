#pragma once

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <system_error>

namespace arcane::host {

class packet_view final {
public:
    static constexpr std::size_t maximum_packet_size = 4096;
    static constexpr std::size_t maximum_tokens = 512;

    explicit packet_view(std::string_view packet) noexcept : packet_(packet) {
        if (packet_.empty() || packet_.size() > maximum_packet_size) {
            return;
        }
        std::size_t cursor = 0;
        while (cursor < packet_.size()) {
            while (cursor < packet_.size() && is_separator(packet_[cursor])) {
                ++cursor;
            }
            if (cursor == packet_.size()) {
                break;
            }
            if (count_ == spans_.size()) {
                valid_ = false;
                return;
            }
            const std::size_t begin = cursor;
            while (cursor < packet_.size() && !is_separator(packet_[cursor])) {
                ++cursor;
            }
            spans_[count_++] = span{
                static_cast<std::uint16_t>(begin),
                static_cast<std::uint16_t>(cursor)};
        }
        valid_ = count_ != 0;
    }

    [[nodiscard]] bool valid() const noexcept { return valid_; }
    [[nodiscard]] std::size_t size() const noexcept { return count_; }
    [[nodiscard]] std::string_view raw() const noexcept { return packet_; }
    [[nodiscard]] std::string_view header() const noexcept { return token(0); }

    [[nodiscard]] std::string_view token(std::size_t index) const noexcept {
        if (index >= count_) {
            return {};
        }
        const span value = spans_[index];
        return packet_.substr(value.begin, value.end - value.begin);
    }

    template <typename Integer>
    [[nodiscard]] bool integer(std::size_t index, Integer& output) const noexcept {
        const std::string_view text = token(index);
        if (text.empty()) {
            return false;
        }
        Integer parsed{};
        const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
        if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
            return false;
        }
        output = parsed;
        return true;
    }

private:
    struct span final {
        std::uint16_t begin = 0;
        std::uint16_t end = 0;
    };

    [[nodiscard]] static constexpr bool is_separator(char value) noexcept {
        return value == ' ' || value == '\v' || value == '\t' || value == '\r' || value == '\n';
    }

    std::string_view packet_;
    std::array<span, maximum_tokens> spans_{};
    std::size_t count_ = 0;
    bool valid_ = false;
};

} // namespace arcane::host
