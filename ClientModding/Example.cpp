#pragma optimize("", off)
#include "Example.h"
#include "Api/DelphiClasses/TLBSWidgetHandler.h"
#include "Api/DelphiClasses/TPlayerObjManager.h"
#include "Utils/Split.h"
#include <Windows.h>

Example::Example(const ClientModdingConfig& Config) noexcept
	: ClientModding(Config)
{
	// If you want to do something before ClientModding::Initialize runs.
	// However, you must use beforeRun in priority - this should only be
	// used when your instruction would not work in beforeRun.
	// The reason is that nearly nothing when this function is called,
	// while beforeRun is called *after* everything is initialized.
	// Exception for packet handling, you can already subscribe here.
}

bool Example::beforeRun() noexcept
{
	auto _ = Logger::PushPopModuleName("Example");
	// This method is called after calling Example::Run().
	// You can expect every widgets and modules provided by this API to work
	// once this is called, everything is ready.
	// You should add here, everything that must be initialized, done once.
	// Example: if you want to create a widget, you should create it here.

	// if (!ratufuWidget.Initialize(TLBSWidgetHandler::getNtInstance()->getGameRootWidget(), [this]{ packetMng.Receive("info test"); }))
	// 	return false;

	if (!arkWidget.Initialize(TLBSWidgetHandler::getNtInstance()->getGameRootWidget(), &packetMng))
		return false;

	// ark_wdg <type>
	// e.g.: ark_wdg 0
	auto onArkWdgPacket = [this](std::string& packet) {
		auto parts = Split(packet, " ");
		if (parts.size() < 2)
			return;

		int windowType = 0;
		try { windowType = std::stoi(parts[1]); }
		catch (...) { return; }

		ArkWidgetType widgetType{};
		if (!ArkWidget::TryParseWindowType(windowType, widgetType))
		{
			Logger::Log("ark_wdg ignored unknown type=%d packet='%s'", windowType, packet.c_str());
			return;
		}

		Logger::Log("ark_wdg trigger: %s", packet.c_str());
		arkWidget.Show(widgetType);
	};

	packetMng.Subscribe(PacketType::RCVD, "ark_wdg", onArkWdgPacket);

	auto onMapOutPacket = [this](std::string& packet) {
		if (!arkWidget.IsVisible())
			return;

		Logger::Log("Received mapout, closing ark widget: %s", packet.c_str());
		arkWidget.Hide();
	};
	packetMng.Subscribe(PacketType::RCVD, "mapout", onMapOutPacket);

	Logger::Success("Successfully initialized");
	return true;
}

void Example::onShowNostaleSplash() noexcept
{
	// This method is called by the game itself, before initializing the game.
}

void Example::onFreeNostaleSplash() noexcept
{
	// This method is called by the game itself, once initializing the game is done.
}

void Example::tick() noexcept
{
	// This method is called every tick once you call Example::Run() and after
	// beforeRun returns true.
	// You should add here, everything that must be done periodically.
	// Example: refreshing the clock if you have one, etc.
	arkWidget.Tick();

	bool isArkVisible = arkWidget.IsVisible();

	const bool isEscapeDown = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
	if (isArkVisible && isEscapeDown && !wasEscapeDown)
	{
		Logger::Log("ESC pressed, closing ark widget");
		arkWidget.Hide();
		isArkVisible = false;
	}
	wasEscapeDown = isEscapeDown;

	auto* playerObjMng = TPlayerObjManager::getNtInstance();
	if (playerObjMng == nullptr)
		return;

	if (isArkVisible)
		playerObjMng->forceStopMovement();
}
