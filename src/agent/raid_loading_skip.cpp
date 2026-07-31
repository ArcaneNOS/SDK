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
alignas(8) volatile LONG64 raid_activity_until_ms = 0;

// A raid keeps talking for as long as it runs, so its packets mark both sides of
// the transition: the join screen follows the first of them, and the exit screen
// follows the last by a second or two. Outside a raid none of these ever arrive,
// so the skip stays disarmed and every other map change keeps its stock loading
// screen - which is the whole point of scoping this to raids.
constexpr LONG64 raid_activity_window_ms = 30'000;

// Verified against the client's own literals rather than assumed: raid, raidf,
// raidfhp, raidfmp, raidbf, raidbfsky, raidmbf, raidmbh, rsfi, rsfm, rsfn, rsfp,
// rdlst and its variants, rboss and rboss2 are all present in the image, and
// nothing outside the raid protocol shares these prefixes.
[[nodiscard]] bool raid_packet_header(std::string_view header) noexcept {
    return header.starts_with("raid") || header.starts_with("rsf") ||
        header.starts_with("rdlst") || header.starts_with("rboss");
}

[[nodiscard]] bool raid_transition_pending() noexcept {
    const LONG64 deadline = ::InterlockedCompareExchange64(&raid_activity_until_ms, 0, 0);
    return deadline != 0 && static_cast<LONG64>(::GetTickCount64()) < deadline;
}

// Zeroes the scene's phase lengths so its own timeline runs out on the frame it
// is read. The scene still starts, advances and finishes exactly as it does
// stock, and still clears the flags that put the world back on screen - it just
// has no time to spend on any of it.
extern "C" void __cdecl arcane_collapse_act_scene_timeline(std::uintptr_t scene) noexcept {
    using namespace contracts::act_scene;
    if (scene == 0 || !raid_transition_pending() ||
        !native_memory::has_access(scene, instance_size, true)) {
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

void observe_raid_loading_packet(std::string_view packet) noexcept {
    const std::size_t separator = packet.find(' ');
    const std::string_view header = packet.substr(
        0, separator == std::string_view::npos ? packet.size() : separator);
    if (!raid_packet_header(header)) {
        return;
    }
    ::InterlockedExchange64(
        &raid_activity_until_ms,
        static_cast<LONG64>(::GetTickCount64()) + raid_activity_window_ms);
}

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

void reset_raid_loading_skip() noexcept {
    ::InterlockedExchange64(&raid_activity_until_ms, 0);
}

} // namespace arcane::agent
