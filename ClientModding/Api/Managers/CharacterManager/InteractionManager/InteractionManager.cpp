#include "InteractionManager.h"

InteractionManager::InteractionManager(const InteractionManagerConfig& Config) noexcept
	: Manager(Config, "InteractionManager")
{
}

bool InteractionManager::initialize() noexcept
{
	Logger::Success("Successfully initialized");
	return true;
}

bool InteractionManager::unload() noexcept
{
	return true;
}

void InteractionManager::tick() noexcept
{
}
