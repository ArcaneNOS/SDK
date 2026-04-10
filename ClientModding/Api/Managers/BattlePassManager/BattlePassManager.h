#pragma once

#include "../Manager.h"
#include "BattlePassConfig.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

class BattlePassManager final : public Manager<BattlePassManagerConfig>
{
public:
	[[nodiscard]] explicit BattlePassManager(const BattlePassManagerConfig& Config) noexcept;

	void ApplyMissionTextOverrideForRenderedRow(uintptr_t widgetAddress, const void* row, uintptr_t rowIndex) noexcept;

protected:
	[[nodiscard]] bool initialize() noexcept override;
	[[nodiscard]] bool unload() noexcept override;
	void tick() noexcept override;

private:
	[[nodiscard]] std::wstring BuildDescriptionText(int16_t missionType, int16_t missionGroup, int32_t currentValue,
		int32_t targetValue, int32_t paramValue, int32_t rawStatusValue, const char* paramText) const;

	[[nodiscard]] static std::wstring MissionGroupName(int16_t missionGroup);

	std::array<std::vector<uint8_t>, 9> textStorage_;
};
