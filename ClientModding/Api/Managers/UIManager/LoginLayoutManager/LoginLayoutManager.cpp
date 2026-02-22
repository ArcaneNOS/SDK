#include "LoginLayoutManager.h"
#include "../../../DelphiClasses/TLBSWidgetHandler.h"
#include "../../../DelphiClasses/TNTNewServerSelectWidget2.h"
#include <algorithm>
#include <limits>
#include <string_view>

namespace
{
	TLBSWidget* findWidgetRecursive(TLBSWidget* parent, std::string_view className, TLBSWidget** outParent = nullptr, int depth = 0)
	{
		if (parent == nullptr || depth > 8)
			return nullptr;

		auto found = parent->findClasses(className);
		if (!found.empty())
		{
			if (outParent) *outParent = parent;
			return found[0];
		}

		auto children = parent->getChildren();
		for (int i = 0; i < (int)children.size(); i++)
		{
			auto* child = children.getItem(i);
			auto* result = findWidgetRecursive(child, className, outParent, depth + 1);
			if (result != nullptr)
				return result;
		}
		return nullptr;
	}

	void hideWidgetTree(TLBSWidget* widget, int depth = 0)
	{
		if (widget == nullptr || depth > 10)
			return;

		widget->setVisible(false);
		widget->setHandlingClick(false);

		auto children = widget->getChildren();
		for (int i = 0; i < (int)children.size(); i++)
			hideWidgetTree(children.getItem(i), depth + 1);
	}
}

LoginLayoutManager::LoginLayoutManager(const LoginLayoutManagerConfig& Config) noexcept
	: Manager(Config, "LoginLayoutManager")
{}

bool LoginLayoutManager::initialize() noexcept
{
	if (!config.Activated)
	{
		Logger::Log("Not activated");
		return true;
	}

	patchLoginServerSelectLayout(true);
	Logger::Success("Successfully initialized");
	return true;
}

bool LoginLayoutManager::unload() noexcept
{
	lastPatchedWidget = 0;
	cachedTargetCenterX = 0;
	return true;
}

void LoginLayoutManager::tick() noexcept
{
	if (!config.Activated)
		return;

	patchLoginServerSelectLayout(false);
}

bool LoginLayoutManager::patchLoginServerSelectLayout(bool verboseLog) noexcept
{
	auto* widgetHandler = TLBSWidgetHandler::getNtInstance();
	if (widgetHandler == nullptr)
		return false;

	auto* root = widgetHandler->getGameRootWidget();
	if (root == nullptr)
		return false;

	auto* serverSelect = findWidgetRecursive(root, TNTNewServerSelectWidget2::NAME);
	if (serverSelect == nullptr)
	{
		lastPatchedWidget = 0;
		cachedTargetCenterX = 0;
		return false;
	}

	auto children = serverSelect->getChildren();
	const int childCount = (int)children.size();
	if (childCount < 34)
		return false;

	const bool isNewWidget = lastPatchedWidget != (uintptr_t)serverSelect;
	const bool shouldLog = verboseLog || isNewWidget;
	if (isNewWidget)
		cachedTargetCenterX = 0;
	lastPatchedWidget = (uintptr_t)serverSelect;

	static constexpr int kLanguageChildSlots[] = {
		0, 1, 2, 3, 13, 14, 15, 16, 17, 18, 19, 20
	};
	static constexpr int kServerChannelSlots[] = {
		4, 5, 6, 7, 8, 9, 10, 11, 12, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33
	};

	auto* directItems = children.getItems();
	if (directItems == nullptr)
		return false;

	if (cachedTargetCenterX == 0)
	{
		static constexpr int kLayoutAnchorSlots[] = { 0, 4, 5 };
		int anchorMinX = (std::numeric_limits<int>::max)();
		int anchorMaxX = (std::numeric_limits<int>::min)();
		for (auto idx : kLayoutAnchorSlots)
		{
			if (idx >= childCount)
				continue;

			auto* child = directItems[idx];
			if (child == nullptr)
				continue;

			const auto b = child->getBorder();
			if (b.botRightX - b.topLeftX <= 0)
				continue;

			anchorMinX = (std::min)(anchorMinX, (int)b.topLeftX);
			anchorMaxX = (std::max)(anchorMaxX, (int)b.botRightX);
		}

		if (anchorMinX <= anchorMaxX)
		{
			cachedTargetCenterX = (anchorMinX + anchorMaxX) / 2;
		}
		else
		{
			const auto ssBorder = serverSelect->getBorder();
			cachedTargetCenterX = (ssBorder.topLeftX + ssBorder.botRightX) / 2;
		}

		if (shouldLog)
			Logger::Log("targetCenterX=%d", cachedTargetCenterX);
	}

	int removedCount = 0;
	for (auto idx : kLanguageChildSlots)
	{
		if (idx >= childCount)
			continue;

		auto* child = directItems[idx];
		if (child == nullptr)
			continue;

		hideWidgetTree(child);
		child->setWidgetSize(0, 0);
		removedCount++;

		if (shouldLog)
		{
			const auto b = child->getBorder();
			Logger::Log("suppressed language child[%d]=%x x=(%d,%d) y=(%d,%d)", idx, (uintptr_t)child, b.topLeftX, b.botRightX, b.topLeftY, b.botRightY);
		}
	}

	int minX = (std::numeric_limits<int>::max)();
	int maxX = (std::numeric_limits<int>::min)();
	int keptCount = 0;
	for (auto idx : kServerChannelSlots)
	{
		if (idx >= childCount)
			continue;

		auto* child = directItems[idx];
		if (child == nullptr)
			continue;

		const auto b = child->getBorder();
		if (b.botRightX - b.topLeftX <= 0)
			continue;

		minX = (std::min)(minX, (int)b.topLeftX);
		maxX = (std::max)(maxX, (int)b.botRightX);
		keptCount++;
	}

	int dx = 0;
	if (keptCount > 0)
	{
		const auto ssBorder = serverSelect->getBorder();
		const int fallbackCenterX = (ssBorder.topLeftX + ssBorder.botRightX) / 2;
		const int targetCenterX = (cachedTargetCenterX != 0) ? cachedTargetCenterX : fallbackCenterX;
		dx = targetCenterX - (minX + maxX) / 2;

		if (dx != 0)
		{
			for (auto idx : kServerChannelSlots)
			{
				if (idx >= childCount)
					continue;

				auto* child = directItems[idx];
				if (child == nullptr)
					continue;

				const auto b = child->getBorder();
				if (b.botRightX - b.topLeftX <= 0)
					continue;

				child->moveWidget((int16_t)dx, 0);
			}
		}
	}

	if (shouldLog)
		Logger::Log("suppressed=%d centered=%d dx=%d targetCenterX=%d", removedCount, keptCount, dx, cachedTargetCenterX);

	return true;
}
