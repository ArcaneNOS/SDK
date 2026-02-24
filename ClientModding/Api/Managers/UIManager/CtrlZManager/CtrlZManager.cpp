#include "CtrlZManager.h"
#include "../../../../Resolver/AddressBook.h"
#include "../../../../MemoryHelper/Patch.h"

CtrlZManager::CtrlZManager(const CtrlZManagerConfig& Config) noexcept
	: Manager(Config, "CtrlZManager")
{}

bool CtrlZManager::initialize() noexcept
{
	if (!config.Activated)
	{
		Logger::Log("Not activated");
		return true;
	}

	auto pattern = (void*)AddressBook::Get().GetRaw(AddressId::Hook_CtrlZ);
	if (pattern == nullptr)
	{
		Logger::Error("Failed scanning pattern");
		return false;
	}
	Logger::Log("pattern = %x", pattern);

	Patch((BYTE*)pattern, (BYTE*)"\x31\xD2\x90", 3);

	Logger::Success("Successfully initialized");
	return true;
}

bool CtrlZManager::unload() noexcept
{
	return false; //todo
}

void CtrlZManager::tick() noexcept
{}
