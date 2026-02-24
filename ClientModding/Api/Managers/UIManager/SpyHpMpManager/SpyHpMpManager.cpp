#include "SpyHpMpManager.h"
#include "../../../../Utils/Logger.h"
#include "../../../../Utils/Split.h"
#include "../../../DelphiClasses/TLBSWidgetHandler.h"
#include "../../../DelphiClasses/TNTMaskingGaugeWidget.h"
#include "../../../DelphiClasses/TNTMonsterSummaryInfoWidget.h"
#include "../../../DelphiClasses/TNTPartySummaryInfoWidget.h"

SpyHpMpManager::SpyHpMpManager(const SpyHpMpManagerConfig& Config) noexcept
	: Manager(Config, "SpyHpMpManager")
{}

bool SpyHpMpManager::initialize() noexcept
{
	TLBSWidgetHandler* ntWidgetHandler = TLBSWidgetHandler::getNtInstance();
	if (ntWidgetHandler == nullptr)
		return false;

	TGameRootWidget* gameRootWidget = ntWidgetHandler->getGameRootWidget();
	if (gameRootWidget == nullptr)
		return false;

	if (config.SpyGroup.Activate)
	{
		std::vector<TLBSWidget*> widgets = gameRootWidget->findClassesWithExpectedSize(TNTPartySummaryInfoWidget::NAME, 4);
		if (widgets.size() == 0)
			return false;

		for (auto i = 0; i < widgets.size(); i++)
		{
			Logger::Log("TNTPartySummaryInfoWidget: %x", widgets[i]);

			std::vector<TLBSWidget*> gauges = widgets[i]->findClassesWithExpectedSize(TNTMaskingGaugeWidget::NAME, 2);
			if (gauges.size() == 0)
				return false;

			TNTMaskingGaugeWidget* hpGauge = reinterpret_cast<TNTMaskingGaugeWidget*>(gauges[0]);
			TNTMaskingGaugeWidget* mpGauge = reinterpret_cast<TNTMaskingGaugeWidget*>(gauges[1]);

			auto spy = Spy::Create(reinterpret_cast<TNTPartySummaryInfoWidget*>(widgets[i]), hpGauge, mpGauge);
			if (!spy.has_value())
				return false;

			groupSpies.push_back(spy.value());
		}
	}
	else
		Logger::Log("SpyGroup not activated");

	Logger::Success("Successfully initialized");
	return true;
}

bool SpyHpMpManager::unload() noexcept
{
	// todo
	return false;
}

void SpyHpMpManager::tick() noexcept
{}

