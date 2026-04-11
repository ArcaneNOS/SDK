#pragma optimize("", off)
#include "Example.h"
#include "Api/CustomClasses/UI/KeyBindManager.h"
#include "Api/CustomClasses/Wrappers/Widgets/GameOptionWidget.h"
#include "Api/DelphiClasses/TLBSWidgetHandler.h"
#include "Api/DelphiClasses/TPlayerObjManager.h"
#include "Api/Managers/CharacterManager/RoleColorManager/RoleColorManager.h"
#include "Utils/Split.h"
#include <string>

namespace
{
	constexpr int kSkullEmoteData = 9000;

	std::string buildSkullEmotePacket()
	{
		const TPlayerObjManager* const playerObjMng = TPlayerObjManager::getNtInstance();
		if (playerObjMng == nullptr || playerObjMng->getCharacterId() <= 0)
		{
			return {};
		}

		return "guri 10 0 " + std::to_string(playerObjMng->getCharacterId()) + " " + std::to_string(kSkullEmoteData);
	}
}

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

	if (!missionWidget.Initialize(TLBSWidgetHandler::getNtInstance()->getGameRootWidget(), &packetMng))
		return false;

	if (!rankedWidget.Initialize(TLBSWidgetHandler::getNtInstance()->getGameRootWidget()))
		return false;

	GameOptionWidget::getInstance();

	KeyBindManager& keyBindManager = KeyBindManager::getInstance();
	keyBindManager.setSkullEmoteCallback([this]()
		{
			const std::string packet = buildSkullEmotePacket();
			if (packet.empty())
			{
				Logger::Error("Unable to send Skull emote: player id is unavailable");
				return;
			}

			// 9000 -> effect 5117 -> NStpe 0x4F11005E / 0x4F11005F
			packetMng.Send(packet);
			Logger::Log("Sent Skull emote packet: %s", packet.c_str());
		});

	// ark_wdg <type>
	// e.g.: ark_wdg 0 (upgrade), ark_wdg 1 (dismantle)
	auto onArkWdgPacket = [this](std::string& packet) {
		auto parts = Split(packet, " ");
		if (parts.size() < 2)
			return;

		int windowType = 0;
		try { windowType = std::stoi(parts[1]); }
		catch (...) { return; }

		ArkWidgetType widgetType{};
		if (!ArkWidget::TryParseWindowType(windowType, widgetType))
			return;

		arkWidget.Show(widgetType);
	};

	packetMng.Subscribe(PacketType::RCVD, "ark_wdg", onArkWdgPacket);

	auto onArkIcoPacket = [](std::string& packet) {
		auto parts = Split(packet, " ");
		if (parts.size() < 2)
			return;

		long imageId = -1;
		try { imageId = std::stol(parts[1]); }
		catch (...) { return; }

		if (imageId < 0)
			RoleColorManager::ClearArkImageId();
		else if (imageId <= 0xFFFF)
			RoleColorManager::SetArkImageId(static_cast<uint16_t>(imageId));
	};
	packetMng.Subscribe(PacketType::RCVD, "ark_ico", onArkIcoPacket);

	auto onRbr4Packet = [this](std::string& packet) {
		missionWidget.EnqueueCustomPacket(packet);
	};
	packetMng.Subscribe(PacketType::RCVD, "rbr4", onRbr4Packet);

	auto onArkRankedPacket = [this](std::string& packet) {
		rankedWidget.EnqueueCustomPacket(packet);
	};
	packetMng.Subscribe(PacketType::RCVD, "ark_rkd", onArkRankedPacket);

	auto onMapOutPacket = [this](std::string& packet) {
		(void)packet;
		if (arkWidget.IsVisible())
			arkWidget.Hide();
		if (rankedWidget.IsVisible())
			rankedWidget.Hide();
	};
	packetMng.Subscribe(PacketType::RCVD, "mapout", onMapOutPacket);

	auto onSentGuriPacket = [](std::string& packet) {
		const auto parts = Split(packet, " ");
		if (parts.size() < 4 || parts[1] != "10")
		{
			return;
		}

		Logger::Log("Observed sent guri 10 packet: %s", packet.c_str());
	};
	packetMng.Subscribe(PacketType::SENT, "guri", onSentGuriPacket);

	// Native raid-list workflow:
	// The built-in client raid types now live in
	// Api/Managers/RaidListManager/NativeRaidCatalog.h.
	// 1. Start from the native client raid catalog instead of dumping pages at runtime:
	// auto raids = RaidLists().GetNativeCatalog();
	// 2. Clone/edit an existing raid type or create a new custom one:
	// auto& kiroPage = raids.GetOrCreatePage(RaidListHeader::Standard, 901);
	// kiroPage.FilterStart = 90;
	// kiroPage.FilterEnd = 99;
	// kiroPage.PrimaryLabel = L"Custom Kiro";
	// kiroPage.SecondaryLabel = L"15 players";
	// auto& customRaid = kiroPage.GetOrCreateEntry(901001);
	// customRaid.MinLevel = 80;
	// customRaid.MaxLevel = 99;
	// customRaid.VisualPrimary = 4;
	// customRaid.VisualSecondary = 0;
	// customRaid.Name = "Custom Kiro";
	// customRaid.VisualTertiary = 0;
	// customRaid.MemberCount = 15;
	// 3. Push it back into the stock client window and show it immediately:
	// RaidLists().SetCustomCatalog(raids, RaidListMergeMode::Replace);
	// RaidLists().ShowCustomPage(RaidListHeader::Standard, 901);
	// 4. If you want to start from a known built-in raid type, you can also do:
	// RaidLists().CloneNativePageToCustom(RaidListHeader::Standard, 23);
	//
	// Native raid publish-list workflow (`rl`):
	// 1. Open the recruiting raid members window once so the client receives the `rl` page.
	// 2. Clone/edit that page:
	// auto publish = RaidLists().GetClientPublishCatalog();
	// auto& publishPage = publish.GetOrCreatePage(0);
	// auto& publishedRaid = publishPage.GetOrCreateEntry(901, "Fizo");
	// publishedRaid.MinLevel = 80;
	// publishedRaid.MaxLevel = 99;
	// publishedRaid.LeaderLevel = 99;
	// publishedRaid.LeaderMorph = -1;
	// publishedRaid.LeaderClass = 1;
	// publishedRaid.LeaderGender = 0;
	// publishedRaid.MemberCount = 15;
	// publishedRaid.LeaderHeroLevel = 0;
	// 3. Push it back into the stock client window and show it immediately:
	// RaidLists().SetCustomPublishCatalog(publish, RaidListMergeMode::Replace);
	// RaidLists().ShowCustomPublishPage(0);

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
	GameOptionWidget::getInstance();
	arkWidget.Tick();
	missionWidget.Tick();
	rankedWidget.Tick();
	bool isArkVisible = arkWidget.IsVisible();
	const bool isMissionVisible = missionWidget.IsVisible();
	const bool isRankedVisible = rankedWidget.IsVisible();

	const bool isEscapeDown = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
	if (isEscapeDown && !wasEscapeDown)
	{
		if (isMissionVisible && missionWidget.ShouldCloseOnEscape())
		{
			missionWidget.Hide();
		}
		else if (isRankedVisible)
		{
			rankedWidget.Hide();
		}
		else if (isArkVisible)
		{
			arkWidget.Hide();
			isArkVisible = false;
		}
	}
	wasEscapeDown = isEscapeDown;

	auto* playerObjMng = TPlayerObjManager::getNtInstance();
	if (playerObjMng == nullptr)
		return;

	if (isArkVisible)
		playerObjMng->forceStopMovement();
}
