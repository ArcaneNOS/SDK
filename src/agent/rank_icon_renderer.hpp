#pragma once

#include <cstdint>

namespace arcane::agent {

void draw_rank_icon(
    std::uintptr_t layout,
    std::uintptr_t player,
    bool role_renderer_fallback) noexcept;

} // namespace arcane::agent
