#pragma optimize("", off)
#include "ClientModding.h"
#include "MemoryHelper/HwndGetter.h"
#include "Utils/Split.h"
#include "Resolver/AddressBook.h"
#include "Api/DelphiClasses/TLBSWidgetHandler.h"
#include "Api/DelphiClasses/TSceneManager.h"
#include "Api/DelphiClasses/TNTCItemDataList.h"
#include "Api/CustomClasses/Wrappers/Widgets/NewCharacterStandardInfoWidget.h"

ClientModding::ClientModding(const ClientModdingConfig& Config) noexcept
	: config(Config)
	, characterMng(Config.CharacterConfig)
	, connectionMng(Config.ConnectionConfig)
	, discordMng(Config.DiscordConfig)
	, mapMng(Config.MapConfig)
	, gameFileMng(Config.GameFileConfig)
	, battlePassMng(Config.BattlePassConfig)
	, packetMng(Config.PacketConfig)
	, raidListMng(Config.RaidListConfig, packetMng)
	, uiMng(Config.UIConfig)
{
	auto _ = Logger::PushPopModuleName("ClientModding");

}

void ClientModding::Run() noexcept
{
	auto _ = Logger::PushPopModuleName("ClientModding");

	if (!beforeRun())
	{
		Logger::Error("Unable to run");
		return;
	}
	Logger::Log("Now running...");
	Logger::Flush();

	while (true)
	{
		Tick();
		Sleep(config.EventLoopDelay);
	}
}

void ClientModding::OnShowNostaleSplash() noexcept
{
	auto _ = Logger::PushPopModuleName("ClientModding");

	if (!ClassSearcher::Initialize())
		return;

	if (!AddressBook::Get().Initialize())
		return;

	if (!gameFileMng.Initialize())
		return;

	if (!discordMng.Initialize())
		return;

	if (!NewCharacterStandardInfoWidget::patchConstructorLayout())
		Logger::Error("Failed to pre-patch character widget constructor layout");

	onShowNostaleSplash();

	Logger::Success("Successfully initialized");
	Logger::Flush();
}

void ClientModding::OnFreeNostaleSplash() noexcept
{
	auto _ = Logger::PushPopModuleName("ClientModding");

	// Resolve singletons via VMT scan now that game objects exist
	AddressBook::Get().ResolveSingletons();

	if (!TLBSWidgetHandler::getNtInstance())
		return;

	if (!TSceneManager::getNtInstance())
		return;

	if (!TNTCItemDataList::getNtInstance())
		return;

	if (!characterMng.Initialize())
		return;

	if (!connectionMng.Initialize())
		return;

	if (!mapMng.Initialize())
		return;

	if (!battlePassMng.Initialize())
		return;

	if (!packetMng.Initialize())
		return;

	if (!raidListMng.Initialize())
		return;

	if (!uiMng.Initialize())
		return;

	onFreeNostaleSplash();
	isReady = true;

	Logger::Success("Successfully initialized");
	Logger::Flush();
}

void ClientModding::Tick() noexcept
{
	characterMng.Tick();
	connectionMng.Tick();
	discordMng.Tick();
	mapMng.Tick();
	gameFileMng.Tick();
	battlePassMng.Tick();
	packetMng.Tick();
	raidListMng.Tick();
	uiMng.Tick();
	tick();
}

