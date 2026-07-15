#pragma once

#include <cstddef>

#include <arcane/ui/wire.hpp>

namespace arcane::agent {

[[nodiscard]] bool install_battle_pass_override_hook() noexcept;
void publish_battle_pass_overrides(
    const ui::wire::widget_record* records,
    std::size_t count) noexcept;
void reset_battle_pass_overrides() noexcept;

} // namespace arcane::agent
