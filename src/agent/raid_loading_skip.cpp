#include "raid_loading_skip.hpp"

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <arcane/contracts/act_scene_contract.hpp>

#include "hooking/inline_detour.hpp"
#include "native_memory.hpp"

namespace arcane::agent {
namespace {

extern "C" std::uintptr_t arcane_act_scene_update_trampoline = 0;

alignas(4) volatile LONG raid_loading_skip_state = 0;

// Zeroes the scene's phase lengths so its own timeline runs out on the frame it
// is read. The scene still starts, advances and finishes exactly as it does
// stock, and still clears the flags that put the world back on screen - it just
// has no time to spend on any of it.
extern "C" void __cdecl arcane_collapse_act_scene_timeline(std::uintptr_t scene) noexcept {
    using namespace contracts::act_scene;
    // Deliberately not scoped to raids any more. The raid scoping asked that a raid packet
    // had arrived in the previous thirty seconds, which a team that sits in the lobby before
    // pressing start does not satisfy - and that is exactly when players reported the artwork
    // coming back. The hook itself is known good: the deployed build installs it (the client's
    // own arcane-sdk-startup.log records feature.raid-loading-skip status=ok), so the arming
    // was the only thing left in this path that could still let a scene through.
    // The cost is that act intro slideshows no longer play anywhere, which is a deliberate
    // trade rather than an oversight.
    if (scene == 0 || !native_memory::has_access(scene, instance_size, true)) {
        return;
    }
    __try {
        if (*reinterpret_cast<const std::uint8_t*>(scene + disabled_offset) != 0) {
            return;
        }
        *reinterpret_cast<std::uint32_t*>(scene + fade_in_offset) = 0;
        *reinterpret_cast<std::uint32_t*>(scene + hold_offset) = 0;
        *reinterpret_cast<std::uint32_t*>(scene + fade_out_offset) = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

extern "C" __declspec(naked) void arcane_act_scene_update_probe() {
    __asm {
        // Entered before the stock prologue, so eax is still the scene.
        pushfd
        pushad
        push eax
        call arcane_collapse_act_scene_timeline
        add esp, 4
        popad
        popfd
        jmp dword ptr [arcane_act_scene_update_trampoline]
    }
}

} // namespace

bool install_raid_loading_skip_hook() noexcept {
    const LONG current = ::InterlockedCompareExchange(&raid_loading_skip_state, 1, 0);
    if (current != 0) {
        return current == 2;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (base == 0) {
        ::InterlockedExchange(&raid_loading_skip_state, 0);
        return false;
    }

    hooking::inline_detour_spec specification{};
    specification.target = reinterpret_cast<std::byte*>(
        base + contracts::act_scene::update_rva);
    specification.hook = arcane_act_scene_update_probe;
    specification.trampoline_slot = &arcane_act_scene_update_trampoline;
    for (std::size_t index = 0; index < contracts::act_scene::update_prologue.size(); ++index) {
        specification.expected[index] = contracts::act_scene::update_prologue[index];
    }
    specification.overwrite_size = contracts::act_scene::update_prologue.size();

    hooking::installed_inline_detour installed{};
    if (!hooking::install_inline_detours(
            std::span<const hooking::inline_detour_spec>(&specification, 1),
            std::span<hooking::installed_inline_detour>(&installed, 1))) {
        arcane_act_scene_update_trampoline = 0;
        ::InterlockedExchange(&raid_loading_skip_state, 0);
        return false;
    }
    ::InterlockedExchange(&raid_loading_skip_state, 2);
    return true;
}

} // namespace arcane::agent
