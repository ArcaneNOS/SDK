#pragma once
#include <cstdint>

#pragma pack(push, 1)

struct TNTMotionSkillData
{
	std::int32_t id;                // 0x00
	std::int32_t effectId;          // 0x04
	std::uint8_t unknown08[0x0C];   // 0x08
	char* name;                     // 0x14 Delphi AnsiString buffer (+0x08)
	std::int16_t motionFamily;      // 0x18
	std::int16_t type;              // 0x1A
	std::uint8_t unknown1C[0x28];   // 0x1C
	char* detailText;               // 0x44
	std::uint8_t unknown48[0x20];   // 0x48
	std::int32_t specialKind;       // 0x68
	std::uint8_t unknown6C[0x7C];   // 0x6C
	char* requirementText;          // 0xE8
	std::uint8_t unknownEC[0x1A0];  // 0xEC
	std::int32_t cooldownMs;        // 0x28C
};
static_assert(sizeof(TNTMotionSkillData) == 0x290, "TNTMotionSkillData does not have a size of 0x290.");

struct TNTMotionRuntimeState
{
	std::uint8_t unknown00[0x08];   // 0x00
	TNTMotionSkillData* skillData;  // 0x08
	std::int32_t iconIdPacked;      // 0x0C low 16 bits = slot icon id
	std::uint8_t stateType;         // 0x10
	std::uint8_t stateFlags;        // 0x11
	std::uint8_t unknown12[0x0E];   // 0x12
	std::uint32_t cooldownTotalMs;  // 0x20
	std::uint32_t cooldownStartTick;// 0x24
};
static_assert(sizeof(TNTMotionRuntimeState) == 0x28, "TNTMotionRuntimeState does not have a size of 0x28.");

struct TNTMotionListItem
{
	TNTMotionRuntimeState* runtimeState; // 0x00
	std::uint32_t flags04;               // 0x04
	std::uint32_t unknown08;             // 0x08
	std::uint32_t unknown0C;             // 0x0C
	std::uint32_t unknown10;             // 0x10
	std::uint32_t unknown14;             // 0x14
	std::uint32_t unknown18;             // 0x18
	std::uint32_t unknown1C;             // 0x1C
};
static_assert(sizeof(TNTMotionListItem) == 0x20, "TNTMotionListItem does not have a size of 0x20.");

#pragma pack(pop)

inline TNTMotionSkillData* getTNTMotionSkillData(TNTMotionListItem* item) noexcept
{
	return item != nullptr && item->runtimeState != nullptr ? item->runtimeState->skillData : nullptr;
}

inline const TNTMotionSkillData* getTNTMotionSkillData(const TNTMotionListItem* item) noexcept
{
	return item != nullptr && item->runtimeState != nullptr ? item->runtimeState->skillData : nullptr;
}

inline void setTNTMotionListItemEntryId(TNTMotionListItem* item, std::int32_t entryId) noexcept
{
	if (item == nullptr)
		return;

	auto* raw = reinterpret_cast<std::uint8_t*>(item);
	*reinterpret_cast<std::int16_t*>(raw + 0x08) = static_cast<std::int16_t>(entryId);
}

inline void setTNTMotionRuntimeStateEntryId(TNTMotionRuntimeState* state, std::int32_t entryId) noexcept
{
	if (state == nullptr)
		return;

	auto* raw = reinterpret_cast<std::uint8_t*>(state);
	*reinterpret_cast<std::int16_t*>(raw + 0x1E) = static_cast<std::int16_t>(entryId);
}

inline void setTNTMotionRuntimeStateSlotIconId(TNTMotionRuntimeState* state, std::int16_t slotIconId) noexcept
{
	if (state == nullptr)
		return;

	auto* raw = reinterpret_cast<std::uint8_t*>(state);
	*reinterpret_cast<std::int16_t*>(raw + 0x0C) = slotIconId;
	*reinterpret_cast<std::int16_t*>(raw + 0x0E) = -1;
}
