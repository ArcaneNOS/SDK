#include "LoginLayoutManager.h"
#include "../../../DelphiClasses/ClassSearcher.h"
#include "../../../DelphiClasses/TEWLabel.h"
#include "../../../DelphiClasses/TEWLabels.h"
#include "../../../DelphiClasses/TLBSWidgetHandler.h"
#include "../../../DelphiClasses/TNTNewServerSelectWidget2.h"
#include <algorithm>
#include <limits>
#include <string_view>
#include <vector>

namespace
{
	constexpr std::string_view kCharacterNewWidgetClassName = "TCharacterNewWidget";
	constexpr uintptr_t kCharacterCreateDescriptionTopOffset = 0x160;
	constexpr uintptr_t kCharacterCreateDescriptionBottomOffset = 0x164;

	TLBSWidget* findWidgetRecursive(TLBSWidget* parent, std::string_view className, TLBSWidget** outParent = nullptr, int depth = 0)
	{
		if (parent == nullptr || depth > 8)
			return nullptr;

		auto found = parent->findClasses(className);
		if (!found.empty())
		{
			if (outParent)
				*outParent = parent;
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

	void collectWidgetsByVtableRecursive(TLBSWidget* root, uintptr_t vtable, std::vector<TLBSWidget*>& out, int depth = 0)
	{
		if (root == nullptr || depth > 12 || vtable == 0)
			return;

		if (root->getVTable() == vtable)
			out.push_back(root);

		auto children = root->getChildren();
		for (int i = 0; i < (int)children.size(); i++)
			collectWidgetsByVtableRecursive(children.getItem(i), vtable, out, depth + 1);
	}

	bool replaceFixedLengthInPlace(wchar_t* text, std::wstring_view needle, std::wstring_view replacement) noexcept
	{
		if (text == nullptr || needle.empty() || needle.size() != replacement.size())
			return false;

		std::wstring_view view(text);
		const size_t pos = view.find(needle);
		if (pos == std::wstring_view::npos)
			return false;

		std::copy(replacement.begin(), replacement.end(), text + pos);
		return true;
	}

	bool patchCharacterCreateWideText(wchar_t* text) noexcept
	{
		bool changed = false;
		changed = replaceFixedLengthInPlace(text, L"Lv.80", L"Lv.56") || changed;
		changed = replaceFixedLengthInPlace(text, L"lv.80", L"lv.56") || changed;
		changed = replaceFixedLengthInPlace(text, L"Level 80", L"Level 56") || changed;
		changed = replaceFixedLengthInPlace(text, L"level 80", L"level 56") || changed;
		return changed;
	}

	void patchCharacterCreateLabels(TLBSWidget* root, bool shouldLog)
	{
		const uintptr_t labelVtable = ClassSearcher::GetClassInfoFromName(std::string(TEWLabel::NAME)).GetVTable();
		const uintptr_t labelsVtable = ClassSearcher::GetClassInfoFromName(std::string("TEWLabels")).GetVTable();

		if (labelVtable != 0)
		{
			std::vector<TLBSWidget*> labels;
			collectWidgetsByVtableRecursive(root, labelVtable, labels);

			for (TLBSWidget* widget : labels)
			{
				auto* label = reinterpret_cast<TEWLabel*>(widget);
				wchar_t* text = label->getText();
				if (text == nullptr)
					continue;

				if (!patchCharacterCreateWideText(text))
					continue;

				if (shouldLog)
				{
					const auto b = label->getBorder();
					Logger::Log("patched character-create label=%x text=\"%ls\" x=(%d,%d) y=(%d,%d)",
						(uintptr_t)label,
						text,
						b.topLeftX,
						b.botRightX,
						b.topLeftY,
						b.botRightY);
				}
			}
		}

		if (labelsVtable != 0)
		{
			std::vector<TLBSWidget*> multiLabels;
			collectWidgetsByVtableRecursive(root, labelsVtable, multiLabels);

			for (TLBSWidget* widget : multiLabels)
			{
				auto* labelsWidget = reinterpret_cast<TEWLabels*>(widget);
				for (int i = 0; i < labelsWidget->getNLines(); i++)
				{
					TextPosition* textPosition = labelsWidget->getTextPosition(i);
					if (textPosition == nullptr)
						continue;

					wchar_t* text = textPosition->getText();
					if (text == nullptr)
						continue;

					if (!patchCharacterCreateWideText(text))
						continue;

					if (shouldLog)
					{
						const auto b = labelsWidget->getBorder();
						Logger::Log("patched character-create multilabel=%x line=%d text=\"%ls\" x=(%d,%d) y=(%d,%d)",
							(uintptr_t)labelsWidget,
							i,
							text,
							b.topLeftX,
							b.botRightX,
							b.topLeftY,
							b.botRightY);
					}
				}
			}
		}

		auto patchDescriptionWidget = [&](uintptr_t widgetOffset, const char* widgetName)
		{
			auto* widget = *reinterpret_cast<TLBSWidget**>(reinterpret_cast<uint8_t*>(root) + widgetOffset);
			if (widget == nullptr)
				return;

			auto* lines = *reinterpret_cast<TextPosition**>(reinterpret_cast<uint8_t*>(widget) + 0x8C);
			const int16_t nLines = *reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(widget) + 0x72);
			if (lines == nullptr || nLines <= 0 || nLines > 16)
				return;

			for (int i = 0; i < nLines; i++)
			{
				wchar_t* text = lines[i].getText();
				if (text == nullptr)
					continue;

				if (!patchCharacterCreateWideText(text))
					continue;

				if (shouldLog)
				{
					Logger::Log("patched character-create %s=%x line=%d text=\"%ls\"",
						widgetName,
						(uintptr_t)widget,
						i,
						text);
				}
			}
		};

		patchDescriptionWidget(kCharacterCreateDescriptionTopOffset, "desc-top");
		patchDescriptionWidget(kCharacterCreateDescriptionBottomOffset, "desc-bottom");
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
	patchCharacterCreationLayout(true);
	Logger::Success("Successfully initialized");
	return true;
}

bool LoginLayoutManager::unload() noexcept
{
	lastPatchedWidget = 0;
	cachedTargetCenterX = 0;
	lastCharacterCreateWidget = 0;
	return true;
}

void LoginLayoutManager::tick() noexcept
{
	if (!config.Activated)
		return;

	patchLoginServerSelectLayout(false);
	patchCharacterCreationLayout(false);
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

bool LoginLayoutManager::patchCharacterCreationLayout(bool verboseLog) noexcept
{
	auto* widgetHandler = TLBSWidgetHandler::getNtInstance();
	if (widgetHandler == nullptr)
		return false;

	auto* root = widgetHandler->getGameRootWidget();
	if (root == nullptr)
		return false;

	const std::string characterNewClassName(kCharacterNewWidgetClassName);
	const auto& characterNewClassInfo = ClassSearcher::GetClassInfoFromName(characterNewClassName);
	if (characterNewClassInfo.GetName() != characterNewClassName)
		return false;

	auto* characterNew = findWidgetRecursive(root, characterNewClassName);
	if (characterNew == nullptr)
	{
		lastCharacterCreateWidget = 0;
		return false;
	}

	const bool isNewWidget = lastCharacterCreateWidget != (uintptr_t)characterNew;
	const bool shouldLog = verboseLog || isNewWidget;
	lastCharacterCreateWidget = (uintptr_t)characterNew;

	patchCharacterCreateLabels(characterNew, shouldLog);
	return true;
}
