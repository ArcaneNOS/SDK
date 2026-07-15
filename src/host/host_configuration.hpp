#pragma once

#include <Windows.h>

#include <array>
#include <cstdint>
#include <string_view>

#include <arcane/ipc/protocol.hpp>

namespace arcane::host {

class host_configuration final {
public:
    static constexpr std::size_t feature_count =
        static_cast<std::size_t>(ipc::feature_id::count);

    host_configuration() noexcept;

    [[nodiscard]] static bool load_or_default(
        std::wstring_view path,
        host_configuration& output) noexcept;

    [[nodiscard]] bool enabled(ipc::feature_id feature) const noexcept;
    [[nodiscard]] std::uint64_t discord_application_id() const noexcept {
        return discord_application_id_;
    }

    // Construction hook used only by the bounded parser in this host module.
    void set_enabled(ipc::feature_id feature, bool enabled) noexcept;

private:
    friend bool parse_configuration_text(
        std::string_view text,
        host_configuration& output) noexcept;

    std::array<bool, feature_count> enabled_{};
    std::uint64_t discord_application_id_ = 0;
};

[[nodiscard]] bool parse_configuration_text(
    std::string_view text,
    host_configuration& output) noexcept;

} // namespace arcane::host
