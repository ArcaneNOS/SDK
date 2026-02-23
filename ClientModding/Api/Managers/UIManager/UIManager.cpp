#include "UIManager.h"
#include "../../CustomClasses/Wrappers/Widgets/NewCharacterStandardInfoWidget.h"

UIManager::UIManager(const UIManagerConfig& Config) noexcept
	: Manager(Config, "UIManager")
	, spyHpMpMng(Config.SpyHpMpConfig)
	, idleMng(Config.IdleConfig)
	, ctrlZMng(Config.CtrlZConfig)
	, loginLayoutMng(Config.LoginLayoutConfig)
{}

bool UIManager::initialize() noexcept
{
	NewCharacterStandardInfoWidget::getInstance();

	if (!spyHpMpMng.Initialize())
		return false;
	if (!idleMng.Initialize())
		return false;
	if (!ctrlZMng.Initialize())
		return false;
	if (!loginLayoutMng.Initialize())
		return false;

	Logger::Success("Successfully initialized");
	return true;
}

bool UIManager::unload() noexcept
{
	bool res = true;

	if (!spyHpMpMng.Unload())
		res = false;
	if (!idleMng.Unload())
		res = false;
	if (!ctrlZMng.Unload())
		res = false;
	if (!loginLayoutMng.Unload())
		res = false;

	return res;
}

void UIManager::tick() noexcept
{
	loginLayoutMng.Tick();
	spyHpMpMng.Tick();
	idleMng.Tick();
	ctrlZMng.Tick();
	NewCharacterStandardInfoWidget::getInstance().tick();
}
