#pragma once
#include "ClientModding.h"
#include "ExampleRatufuWidget.h"
#include "ArkWidget.h"
#include "MissionWidget.h"
#include "MotionEmoteManager.h"
#include "RankedWidget.h"
#include <cstdint>

class Example : public ClientModding // We need to inherit from ClientModding
{
public:
	[[nodiscard]] explicit Example(const ClientModdingConfig& Config) noexcept;

private:
	[[nodiscard]] bool beforeRun() noexcept override;
	void onShowNostaleSplash() noexcept override;
	void onFreeNostaleSplash() noexcept override;
	void tick() noexcept override;

	ExampleRatufuWidget ratufuWidget;
	ArkWidget arkWidget;
	MissionWidget missionWidget;
	MotionEmoteManager motionEmoteManager;
	RankedWidget rankedWidget;
	bool wasEscapeDown{ false };
};
