#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

struct BattlePassMissionTextOverride
{
	// Supported tokens:
	// {type}       -> mission_type
	// {group}      -> Daily / Weekly / Seasonal
	// {current}    -> current progress
	// {target}     -> target progress
	// {param}      -> numeric tracking parameter
	// {raw_status} -> raw status/timer value
	// {param_text} -> parsed string parameter when the client has one
	std::wstring DescriptionTemplate;
};

using battlePassMissionTextOverrideMap = std::unordered_map<int16_t, BattlePassMissionTextOverride>;

struct BattlePassManagerConfig
{
	battlePassMissionTextOverrideMap MissionTextOverrides;
};
