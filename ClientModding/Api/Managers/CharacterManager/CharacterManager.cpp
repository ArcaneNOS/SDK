#include "CharacterManager.h"

CharacterManager::CharacterManager(const CharacterManagerConfig& Config) noexcept
	: Manager(Config, "CharacterManager")
	, stuffMng(Config.StuffConfig)
	, interactionMng(Config.InteractionConfig)
	, roleColorMng(Config.RoleColorConfig)
{}

bool CharacterManager::initialize() noexcept
{
	if (!stuffMng.Initialize())
		return false;

	if (!interactionMng.Initialize())
		return false;

	if (!roleColorMng.Initialize())
		return false;

	return true;
}

bool CharacterManager::unload() noexcept
{
	bool res = true;

	if (!stuffMng.Unload())
		res = false;

	if (!interactionMng.Unload())
		res = false;

	if (!roleColorMng.Unload())
		res = false;

	return res;
}

void CharacterManager::tick() noexcept
{
	stuffMng.Tick();
	interactionMng.Tick();
	roleColorMng.Tick();
}
