#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace arcane::contracts::act_scene {

// Arcane.exe 0.9.3.3252, TNTActScene: VMT 0x005ABF38, 92 bytes, < TLBSWidget.
//
// This is the loading screen the client shows across an act transition. It is a
// slideshow, not a widget anything can hide: its constructor builds a
// TParsingActScene (VMT 0x005ABEC0) holding the act's image list, and its update
// walks that list on a GetTickCount timeline of fade in, hold, fade out.
//
// Neither class is reachable by a normal cross-reference, because the client
// loads the class reference out of the VMT's own self pointer
// (`mov eax, [0x5ABE74]` at 0x005AF892) rather than using the VMT as an
// immediate.
inline constexpr std::uint32_t update_rva = 0x001AFAC8U;
inline constexpr std::array<std::byte, 6> update_prologue{
    std::byte{0x53}, std::byte{0x56}, std::byte{0x57},
    std::byte{0x83}, std::byte{0xC4}, std::byte{0xD0}};

// The timeline, all milliseconds measured from phase_start.
//
// Each phase is bounds-checked against its own length before the fade maths
// runs - `cmp eax, ecx / jae` at 0x005AFC5E guards the `fdivp` at 0x005AFCA1,
// and the earlier phases follow the same shape. A zero length therefore takes
// the comparison branch every time, which both advances the scene immediately
// and means the division by the phase length is never reached. That is what
// makes collapsing the timeline safe rather than a divide by zero in the middle
// of the render loop.
inline constexpr std::uint32_t phase_start_offset = 0x30U;
inline constexpr std::uint32_t fade_in_offset = 0x34U;
inline constexpr std::uint32_t hold_offset = 0x38U;
inline constexpr std::uint32_t fade_out_offset = 0x3CU;

// Non-zero once the scene has finished; its update returns immediately after.
inline constexpr std::uint32_t disabled_offset = 0x58U;

inline constexpr std::size_t instance_size = 92U;

} // namespace arcane::contracts::act_scene
