#include "NpcTalkRangeManager.h"
#include "../../../../../Resolver/AddressBook.h"
#include "../../../../../MemoryHelper/Patch.h"
#include "../../../../DelphiClasses/TPlayerObjManager.h"

NpcTalkRangeManager::NpcTalkRangeManager(const NpcTalkRangeManagerConfig& Config) noexcept
	: Manager(Config, "NpcTalkRangeManager")
{}

bool NpcTalkRangeManager::initialize() noexcept
{
	auto patternDefaultRange = (void*)AddressBook::Get().GetRaw(AddressId::Hook_NpcTalkDefaultRange);
	if (patternDefaultRange == nullptr)
	{
		Logger::Error("Failed scanning pattern");
		return false;
	}
	Logger::Log("patternDefaultRange = %x", patternDefaultRange);

	Patch((BYTE*)patternDefaultRange, (BYTE*)&config.DefaultTalkRange, 2);

	Logger::Success("Successfully initialized");
	return true;
}

bool NpcTalkRangeManager::unload() noexcept
{
	return false; // TODO
}

void NpcTalkRangeManager::tick() noexcept
{}

void NpcTalkRangeManager::SetCurrentRange(int16_t Range) noexcept
{
	TPlayerObjManager::getNtInstance()->setNpcTalkRange(Range);
}
