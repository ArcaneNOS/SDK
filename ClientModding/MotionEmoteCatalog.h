#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

struct MotionEmoteDefinition
{
	std::int32_t entryId;
	std::int32_t packetMotionId;
	std::int16_t slotIconId;
	const char* name;
	const char* detail;
};

inline constexpr std::array<MotionEmoteDefinition, 1> kMotionEmoteDefinitions{ {
	{ 9000, 9000, 9000, "Skull", "Skull" },
} };

inline constexpr std::size_t kMotionEmotePlaceholderCount = 0;
inline constexpr std::int32_t kMotionEmotePlaceholderBaseId = 10000;
inline constexpr std::int16_t kMotionEmotePlaceholderSlotIconId = 0;
