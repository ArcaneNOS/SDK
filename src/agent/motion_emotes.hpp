#pragma once

#include <Windows.h>

namespace arcane::agent {

// Loads the bounded MotionEmoteConfig.ini catalog next to the SDK agent.
// Missing/invalid optional rows are ignored; the message path remains stock.
[[nodiscard]] bool initialize_motion_emotes(HMODULE module) noexcept;

// Runs only on the client UI thread. Returns true when a configured motion
// hotkey was consumed and the caller should replace the MSG with WM_NULL.
[[nodiscard]] bool handle_motion_emote_message(const MSG& message) noexcept;

} // namespace arcane::agent
