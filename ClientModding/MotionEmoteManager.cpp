#include "MotionEmoteManager.h"
#include "Api/CustomClasses/UI/KeyBindManager.h"
#include "Api/DelphiClasses/TEWCustomPanelWidget.h"
#include "Api/DelphiClasses/TNTIconWidget.h"
#include "Api/DelphiClasses/TNTItemList.h"
#include "Api/DelphiClasses/TNTNewCharacterSkillInfoWidget.h"
#include "Api/DelphiClasses/TPlayerObjManager.h"
#include "Api/Properties/Graphical/IconProperties.h"
#include "Api/Managers/PacketManager/PacketManager.h"
#include "Api/Properties/Graphical/Bgra.h"
#include "MemoryHelper/Patch.h"
#include "Resolver/AddressBook.h"
#include "Resolver/AddressId.h"
#include "Utils/Logger.h"
#include <algorithm>
#include <cstring>
#include <string>

namespace
{
	constexpr std::uint8_t kMotionTabIndex = 3;
	constexpr std::size_t kVisibleSlotCount = 24;
	constexpr std::int16_t kOverlayInset = 1;
	const Bgra kSlotCoverFill(0x98, 0x6D, 0x35, 0xFF);
	const Bgra kSlotCoverBorder(0x62, 0x44, 0x1B, 0xFF);

	MotionEmoteManager* gMotionEmoteManager = nullptr;
	uintptr_t gOriginalMotionDispatch = 0;
	std::uint8_t gMotionDispatchHandled = 0;

	template<typename TStorage, typename T>
	T* storageAs(TStorage& storage) noexcept
	{
		return reinterpret_cast<T*>(storage.bytes);
	}

	template<typename TStorage, typename T>
	const T* storageAs(const TStorage& storage) noexcept
	{
		return reinterpret_cast<const T*>(storage.bytes);
	}

	[[nodiscard]] TNTMotionListItem* getListItem(void* itemAddress) noexcept
	{
		return reinterpret_cast<TNTMotionListItem*>(itemAddress);
	}

	[[nodiscard]] const TNTMotionListItem* getListItem(const void* itemAddress) noexcept
	{
		return reinterpret_cast<const TNTMotionListItem*>(itemAddress);
	}

	[[nodiscard]] bool isPlaceholderEntryId(std::int32_t id) noexcept
	{
		return id >= kMotionEmotePlaceholderBaseId &&
			id < (kMotionEmotePlaceholderBaseId + static_cast<std::int32_t>(kMotionEmotePlaceholderCount));
	}

	[[nodiscard]] std::size_t getCustomEntryIndex(std::int32_t id) noexcept
	{
		for (std::size_t index = 0; index < kMotionEmoteDefinitions.size(); ++index)
		{
			if (kMotionEmoteDefinitions[index].entryId == id)
				return index;
		}

		return kMotionEmoteDefinitions.size();
	}

	[[nodiscard]] bool isManagedMotionEntryId(std::int32_t id) noexcept
	{
		return isPlaceholderEntryId(id) || getCustomEntryIndex(id) != kMotionEmoteDefinitions.size();
	}

	[[nodiscard]] bool patchCallInstruction(uintptr_t callSite, void* target) noexcept
	{
		if (callSite == 0 || target == nullptr)
			return false;

		BYTE patch[5]{ 0xE8 };
		*reinterpret_cast<std::int32_t*>(patch + 1) = static_cast<std::int32_t>(
			reinterpret_cast<uintptr_t>(target) - (callSite + sizeof(patch)));

		if (!Patch(reinterpret_cast<BYTE*>(callSite), patch, sizeof(patch)))
			return false;

		FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(callSite), sizeof(patch));
		return true;
	}

	[[nodiscard]] const TNTMotionSkillData* getVisibleIconSkillData(const TNTTimeAniIcon* icon) noexcept
	{
		if (icon == nullptr)
			return nullptr;

		const auto* item = getListItem(reinterpret_cast<const std::uint8_t*>(icon) + 0xB0);
		return getTNTMotionSkillData(item);
	}

	[[nodiscard]] std::string formatKeyCode(KeyCode keyCode) noexcept
	{
		switch (keyCode)
		{
		case KeyCode::ENTER: return "Enter";
		case KeyCode::TAB: return "Tab";
		case KeyCode::SPACE: return "Space";
		case KeyCode::ESC: return "Esc";
		case KeyCode::COMMA: return ",";
		case KeyCode::MINUS: return "-";
		case KeyCode::_0: return "0";
		case KeyCode::_1: return "1";
		case KeyCode::_2: return "2";
		case KeyCode::_3: return "3";
		case KeyCode::_4: return "4";
		case KeyCode::_5: return "5";
		case KeyCode::_6: return "6";
		case KeyCode::_7: return "7";
		case KeyCode::_8: return "8";
		case KeyCode::_9: return "9";
		case KeyCode::A: return "A";
		case KeyCode::B: return "B";
		case KeyCode::C: return "C";
		case KeyCode::D: return "D";
		case KeyCode::E: return "E";
		case KeyCode::F: return "F";
		case KeyCode::G: return "G";
		case KeyCode::H: return "H";
		case KeyCode::I: return "I";
		case KeyCode::J: return "J";
		case KeyCode::K: return "K";
		case KeyCode::L: return "L";
		case KeyCode::M: return "M";
		case KeyCode::N: return "N";
		case KeyCode::O: return "O";
		case KeyCode::P: return "P";
		case KeyCode::Q: return "Q";
		case KeyCode::R: return "R";
		case KeyCode::S: return "S";
		case KeyCode::T: return "T";
		case KeyCode::U: return "U";
		case KeyCode::V: return "V";
		case KeyCode::W: return "W";
		case KeyCode::X: return "X";
		case KeyCode::Y: return "Y";
		case KeyCode::Z: return "Z";
		case KeyCode::F1: return "F1";
		case KeyCode::F2: return "F2";
		case KeyCode::F3: return "F3";
		case KeyCode::F4: return "F4";
		case KeyCode::F5: return "F5";
		case KeyCode::F6: return "F6";
		case KeyCode::F7: return "F7";
		case KeyCode::F8: return "F8";
		case KeyCode::F9: return "F9";
		case KeyCode::F10: return "F10";
		case KeyCode::F11: return "F11";
		case KeyCode::F12: return "F12";
		default:
			break;
		}

		return "?";
	}

	[[nodiscard]] std::string formatKeyBind(const KeyBind& keyBind) noexcept
	{
		std::string out;

		switch (keyBind.second)
		{
		case KeyModifier::SHIFT:
			out += "Shift + ";
			break;
		case KeyModifier::ALT:
			out += "Alt + ";
			break;
		case KeyModifier::ALTSHIFT:
			out += "Alt + Shift + ";
			break;
		case KeyModifier::CTRL:
			out += "Ctrl + ";
			break;
		case KeyModifier::CTRLSHIFT:
			out += "Ctrl + Shift + ";
			break;
		case KeyModifier::CTRLALT:
			out += "Ctrl + Alt + ";
			break;
		case KeyModifier::CTRLALTSHIFT:
			out += "Ctrl + Alt + Shift + ";
			break;
		default:
			break;
		}

		out += formatKeyCode(keyBind.first);
		return out;
	}

	[[nodiscard]] std::string buildMotionDisplayName(const MotionEmoteDefinition& definition) noexcept
	{
		return std::string(definition.name) + " (" +
			formatKeyBind(KeyBindManager::getInstance().getSkullEmoteKey()) + ")";
	}

	[[nodiscard]] std::string buildMotionDetailText(const MotionEmoteDefinition& definition) noexcept
	{
		return "Double-click or press " +
			formatKeyBind(KeyBindManager::getInstance().getSkullEmoteKey()) +
			" to cast " + definition.name + ".";
	}

	void configureOverlayPanel(TEWCustomPanelWidget* panel) noexcept
	{
		if (panel == nullptr)
			return;

		panel->setPanelFillColor(kSlotCoverFill);
		panel->setPanelBorderColor(kSlotCoverBorder);
		panel->setPanelImageData(ImageData());
		panel->setHandlingClick(false);
		panel->setVisible(false);
	}

	void configureOverlayIcon(TNTIconWidget* icon) noexcept
	{
		if (icon == nullptr)
			return;

		icon->setIconProperties(nullptr);
		icon->setWidgetBgra(Bgra(0xFF, 0xFF, 0xFF, 0xFF));
		icon->setResized(true);
		icon->setHandlingClick(false);
		icon->setVisible(false);
	}

	[[nodiscard]] Border makeOverlayBorder(const TLBSWidget* widget) noexcept
	{
		if (widget == nullptr)
			return Border();

		const Border border = widget->getBorder();
		const int width = (std::max)(static_cast<int>(border.botRightX - border.topLeftX) - (kOverlayInset * 2), 1);
		const int height = (std::max)(static_cast<int>(border.botRightY - border.topLeftY) - (kOverlayInset * 2), 1);
		return Border(
			static_cast<std::int16_t>(border.topLeftX + kOverlayInset),
			static_cast<std::int16_t>(border.topLeftY + kOverlayInset),
			static_cast<std::int16_t>(width),
			static_cast<std::int16_t>(height));
	}

	[[nodiscard]] IconProperties* buildOverlayIconProperties(std::int16_t iconId) noexcept
	{
		if (iconId <= 0)
			return nullptr;

		auto* iconProperties = new IconProperties();
		std::memset(iconProperties, 0, sizeof(IconProperties));
		iconProperties->setImageId(iconId);
		return iconProperties;
	}

	[[nodiscard]] bool __cdecl tryHandleMotionDispatchThunk(void* itemWrapper) noexcept
	{
		return gMotionEmoteManager != nullptr && gMotionEmoteManager->HandleMotionDispatch(itemWrapper);
	}

	extern "C" __declspec(naked) void motionDispatchThunk() noexcept
	{
		__asm
		{
			pushfd
			pushad
			push edx
			call tryHandleMotionDispatchThunk
			add esp, 4
			mov gMotionDispatchHandled, al
			popad
			popfd

			cmp gMotionDispatchHandled, 0
			jne handled
			jmp gOriginalMotionDispatch

		handled:
			ret
		}
	}
}

bool MotionEmoteManager::Initialize(PacketManager* packetManager) noexcept
{
	packetManager_ = packetManager;
	gMotionEmoteManager = this;

	for (std::size_t index = 0; index < kMotionEmoteDefinitions.size(); ++index)
	{
		auto& runtime = customEntries_[index];
		const auto& definition = kMotionEmoteDefinitions[index];

		runtime.name.set(buildMotionDisplayName(definition).c_str());
		runtime.detail.set(buildMotionDetailText(definition).c_str());
		runtime.slotIconProperties = buildOverlayIconProperties(definition.slotIconId);
	}

	placeholderName_.set("");
	placeholderDetail_.set("");

	if constexpr (kMotionEmoteDefinitions.size() > 0)
	{
		KeyBindManager::getInstance().setSkullEmoteCallback([this]()
			{
				sendMotionEmote(kMotionEmoteDefinitions.front().packetMotionId);
			});
	}

	for (const auto& definition : kMotionEmoteDefinitions)
	{
		if (!TNTNewCharacterSkillInfoWidget::addMotionSkillEvent(
			definition.entryId,
			[this, packetMotionId = definition.packetMotionId]()
			{
				sendMotionEmote(packetMotionId);
			}))
		{
			Logger::Error("Failed to register native Motion event for custom emote id %d", definition.entryId);
		}
	}

	return installMotionDispatchHook();
}

void MotionEmoteManager::Tick() noexcept
{
	auto* widget = AddressBook::Get().Get<TNTNewCharacterSkillInfoWidget*>(AddressId::Widget_TNTNewCharacterSkillInfoWidget);
	if (widget == nullptr)
	{
		boundMotionList_ = 0;
		overlayOwner_ = nullptr;
		return;
	}

	for (std::size_t index = 0; index < kMotionEmoteDefinitions.size(); ++index)
	{
		auto& runtime = customEntries_[index];
		const auto& definition = kMotionEmoteDefinitions[index];
		const std::string displayName = buildMotionDisplayName(definition);
		const std::string detailText = buildMotionDetailText(definition);

		if (runtime.name.get() == nullptr || displayName != runtime.name.get())
		{
			runtime.name.set(displayName.c_str());
		}

		if (runtime.detail.get() == nullptr || detailText != runtime.detail.get())
		{
			runtime.detail.set(detailText.c_str());
		}

		if (storageInitialized_)
		{
			auto* entrySkill = storageAs<MotionSkillStorage, TNTMotionSkillData>(runtime.skillStorage);
			entrySkill->name = runtime.name.get();
			entrySkill->detailText = runtime.detail.get();
			entrySkill->requirementText = runtime.detail.get();
		}
	}

	ensureVisibleSlotOverlays(widget);
	tryInjectEntries(widget);
	syncVisibleSlotOverlays(widget);
}

bool MotionEmoteManager::HandleMotionDispatch(const void* itemWrapper) noexcept
{
	const TNTMotionListItem* item = getListItem(itemWrapper);
	const TNTMotionSkillData* skillData = getTNTMotionSkillData(item);
	if (skillData == nullptr || !isManagedMotionEntryId(skillData->id))
		return false;

	if (isPlaceholderEntryId(skillData->id))
	{
		Logger::Log("Ignoring placeholder Motion slot click for id %d", skillData->id);
		return true;
	}

	const std::size_t customEntryIndex = getCustomEntryIndex(skillData->id);
	if (customEntryIndex >= kMotionEmoteDefinitions.size())
		return false;

	const auto& definition = kMotionEmoteDefinitions[customEntryIndex];
	Logger::Log("Handling custom Motion emote click for id %d -> guri motion %d",
		definition.entryId,
		definition.packetMotionId);
	return sendMotionEmote(definition.packetMotionId);
}

bool MotionEmoteManager::installMotionDispatchHook() noexcept
{
	if (hookInstalled_)
		return true;

	const uintptr_t callSite = AddressBook::Get().GetRaw(AddressId::Hook_MotionDispatchCallsite);
	if (callSite == 0)
	{
		Logger::Error("Failed to resolve Motion dispatch call site from AddressBook");
		return false;
	}

	const std::int32_t originalRelative = *reinterpret_cast<std::int32_t*>(callSite + 1);
	gOriginalMotionDispatch = callSite + 5 + originalRelative;
	if (gOriginalMotionDispatch == 0)
	{
		Logger::Error("Failed to resolve original Motion dispatch target");
		return false;
	}

	if (!patchCallInstruction(callSite, reinterpret_cast<void*>(motionDispatchThunk)))
	{
		Logger::Error("Failed to patch Motion dispatch call site at %p", reinterpret_cast<void*>(callSite));
		return false;
	}

	Logger::Log("Installed Motion dispatch hook at %p -> %p (orig=%p)",
		reinterpret_cast<void*>(callSite),
		reinterpret_cast<void*>(motionDispatchThunk),
		reinterpret_cast<void*>(gOriginalMotionDispatch));
	hookInstalled_ = true;
	return true;
}

void MotionEmoteManager::tryInjectEntries(TNTNewCharacterSkillInfoWidget* widget) noexcept
{
	if (widget == nullptr)
		return;

	auto* motionList = widget->getMotionList();
	if (motionList == nullptr)
		return;

	const uintptr_t motionListAddress = reinterpret_cast<uintptr_t>(motionList);
	if (boundMotionList_ != motionListAddress)
	{
		boundMotionList_ = motionListAddress;
		Logger::Log("Tracking Motion list at %p", reinterpret_cast<void*>(motionListAddress));
	}

	if (containsCustomEntries(motionList))
		return;

	const TNTMotionListItem* templateItem = findTemplateItem(motionList);
	if (templateItem == nullptr)
	{
		Logger::Error("Failed to find a native Motion template entry");
		return;
	}

	if (!storageInitialized_)
	{
		for (std::size_t index = 0; index < kMotionEmoteDefinitions.size(); ++index)
			cloneCustomEntry(index, templateItem);

		for (std::size_t index = 0; index < kMotionEmotePlaceholderCount; ++index)
			clonePlaceholderEntry(index, templateItem);

		storageInitialized_ = true;
	}

	for (auto& runtime : customEntries_)
		motionList->push_back(storageAs<MotionItemStorage, TNTMotionListItem>(runtime.itemStorage));

	for (std::size_t index = 0; index < kMotionEmotePlaceholderCount; ++index)
		motionList->push_back(storageAs<MotionItemStorage, TNTMotionListItem>(placeholderItemStorage_[index]));

	Logger::Log("Injected Motion entries: %d custom + %d placeholders (total=%u)",
		static_cast<int>(kMotionEmoteDefinitions.size()),
		static_cast<int>(kMotionEmotePlaceholderCount),
		static_cast<unsigned int>(motionList->size()));

	refreshIfVisible(widget);
}

bool MotionEmoteManager::containsCustomEntries(TNTItemList* motionList) const noexcept
{
	if (motionList == nullptr)
		return false;

	std::size_t foundCustomCount = 0;
	std::size_t foundPlaceholderCount = 0;

	for (int index = 0; index < static_cast<int>(motionList->size()); ++index)
	{
		const auto* item = getListItem(motionList->getItem(index));
		const TNTMotionSkillData* skillData = getTNTMotionSkillData(item);
		if (skillData == nullptr)
			continue;

		if (getCustomEntryIndex(skillData->id) != kMotionEmoteDefinitions.size())
		{
			++foundCustomCount;
			continue;
		}

		if (isPlaceholderEntryId(skillData->id))
			++foundPlaceholderCount;
	}

	return foundCustomCount >= kMotionEmoteDefinitions.size() &&
		foundPlaceholderCount >= kMotionEmotePlaceholderCount;
}

const TNTMotionListItem* MotionEmoteManager::findTemplateItem(TNTItemList* motionList) const noexcept
{
	if (motionList == nullptr)
		return nullptr;

	const TNTMotionListItem* fallback = nullptr;

	for (int index = 0; index < static_cast<int>(motionList->size()); ++index)
	{
		const auto* item = getListItem(motionList->getItem(index));
		const TNTMotionSkillData* skillData = getTNTMotionSkillData(item);
		if (skillData == nullptr || skillData->type != 3 || skillData->motionFamily != 10 || skillData->effectId <= 0)
			continue;

		if (fallback == nullptr)
			fallback = item;

		if (skillData->id >= 973 && skillData->id <= 1000 && skillData->effectId >= 5000)
			return item;
	}

	return fallback;
}

void MotionEmoteManager::cloneCustomEntry(std::size_t entryIndex, const TNTMotionListItem* templateItem) noexcept
{
	if (entryIndex >= customEntries_.size() || templateItem == nullptr ||
		templateItem->runtimeState == nullptr || templateItem->runtimeState->skillData == nullptr)
	{
		return;
	}

	auto& runtime = customEntries_[entryIndex];
	const auto& definition = kMotionEmoteDefinitions[entryIndex];

	auto* entryItem = storageAs<MotionItemStorage, TNTMotionListItem>(runtime.itemStorage);
	auto* entryState = storageAs<MotionStateStorage, TNTMotionRuntimeState>(runtime.stateStorage);
	auto* entrySkill = storageAs<MotionSkillStorage, TNTMotionSkillData>(runtime.skillStorage);

	std::memcpy(entryItem, templateItem, sizeof(TNTMotionListItem));
	std::memcpy(entryState, templateItem->runtimeState, sizeof(TNTMotionRuntimeState));
	std::memcpy(entrySkill, templateItem->runtimeState->skillData, sizeof(TNTMotionSkillData));

	entryItem->runtimeState = entryState;
	entryState->skillData = entrySkill;
	entryState->cooldownTotalMs = 0;
	entryState->cooldownStartTick = 0;
	setTNTMotionListItemEntryId(entryItem, definition.entryId);
	setTNTMotionRuntimeStateEntryId(entryState, definition.entryId);
	setTNTMotionRuntimeStateSlotIconId(entryState, definition.slotIconId);
	entrySkill->id = definition.entryId;
	entrySkill->effectId = definition.slotIconId;
	entrySkill->name = runtime.name.get();
	entrySkill->motionFamily = 10;
	entrySkill->type = 3;
	entrySkill->detailText = runtime.detail.get();
	entrySkill->requirementText = runtime.detail.get();
	entrySkill->cooldownMs = 0;
	entrySkill->specialKind = 0;
}

void MotionEmoteManager::clonePlaceholderEntry(std::size_t placeholderIndex, const TNTMotionListItem* templateItem) noexcept
{
	if (placeholderIndex >= kMotionEmotePlaceholderCount || templateItem == nullptr ||
		templateItem->runtimeState == nullptr || templateItem->runtimeState->skillData == nullptr)
	{
		return;
	}

	auto* placeholderItem = storageAs<MotionItemStorage, TNTMotionListItem>(placeholderItemStorage_[placeholderIndex]);
	auto* placeholderState = storageAs<MotionStateStorage, TNTMotionRuntimeState>(placeholderStateStorage_[placeholderIndex]);
	auto* placeholderSkill = storageAs<MotionSkillStorage, TNTMotionSkillData>(placeholderSkillStorage_[placeholderIndex]);

	std::memcpy(placeholderItem, templateItem, sizeof(TNTMotionListItem));
	std::memcpy(placeholderState, templateItem->runtimeState, sizeof(TNTMotionRuntimeState));
	std::memcpy(placeholderSkill, templateItem->runtimeState->skillData, sizeof(TNTMotionSkillData));

	placeholderItem->runtimeState = placeholderState;
	placeholderState->skillData = placeholderSkill;
	placeholderState->cooldownTotalMs = 0;
	placeholderState->cooldownStartTick = 0;
	placeholderSkill->id = kMotionEmotePlaceholderBaseId + static_cast<std::int32_t>(placeholderIndex);
	placeholderSkill->effectId = kMotionEmotePlaceholderSlotIconId;
	placeholderSkill->name = placeholderName_.get();
	placeholderSkill->motionFamily = 10;
	placeholderSkill->type = 3;
	placeholderSkill->detailText = placeholderDetail_.get();
	placeholderSkill->requirementText = placeholderDetail_.get();
	placeholderSkill->cooldownMs = 0;
	placeholderSkill->specialKind = 0;
	setTNTMotionListItemEntryId(placeholderItem, placeholderSkill->id);
	setTNTMotionRuntimeStateEntryId(placeholderState, placeholderSkill->id);
	setTNTMotionRuntimeStateSlotIconId(placeholderState, kMotionEmotePlaceholderSlotIconId);
}

void MotionEmoteManager::ensureVisibleSlotOverlays(TNTNewCharacterSkillInfoWidget* widget) noexcept
{
	if (widget == nullptr)
		return;

	if (overlayOwner_ != widget)
	{
		overlayOwner_ = widget;
		slotCoverOverlays_.fill(nullptr);
		slotIconOverlays_.fill(nullptr);
	}

	for (std::size_t slotIndex = 0; slotIndex < kVisibleSlotCount; ++slotIndex)
	{
		auto* icon = widget->aSlotsAniIcons[slotIndex];
		if (icon == nullptr)
			continue;

		const Border overlayBorder = makeOverlayBorder(icon);

		if (slotCoverOverlays_[slotIndex] == nullptr)
		{
			auto* overlayCover = new TEWCustomPanelWidget(
				widget,
				overlayBorder,
				ImageData(),
				ImagePadding());
			configureOverlayPanel(overlayCover);
			widget->addWidget(overlayCover);
			slotCoverOverlays_[slotIndex] = overlayCover;
		}

		if (slotIconOverlays_[slotIndex] == nullptr)
		{
			auto* overlayIcon = new TNTIconWidget(
				widget,
				overlayBorder,
				0,
				0);
			configureOverlayIcon(overlayIcon);
			widget->addWidget(overlayIcon);
			slotIconOverlays_[slotIndex] = overlayIcon;
		}
	}
}

void MotionEmoteManager::syncVisibleSlotOverlays(TNTNewCharacterSkillInfoWidget* widget) noexcept
{
	if (widget == nullptr)
		return;

	ensureVisibleSlotOverlays(widget);

	const auto currentTab = *reinterpret_cast<const std::uint8_t*>(reinterpret_cast<const std::uint8_t*>(widget) + 0xD8);
	const bool motionTabVisible = currentTab == kMotionTabIndex;

	for (std::size_t slotIndex = 0; slotIndex < kVisibleSlotCount; ++slotIndex)
	{
		auto* icon = widget->aSlotsAniIcons[slotIndex];
		auto* overlayCover = slotCoverOverlays_[slotIndex];
		auto* overlayIcon = slotIconOverlays_[slotIndex];
		if (icon == nullptr || overlayCover == nullptr || overlayIcon == nullptr)
			continue;

		const Border overlayBorder = makeOverlayBorder(icon);
		overlayCover->setWidgetBorder(overlayBorder);
		overlayIcon->setWidgetBorder(overlayBorder);

		const TNTMotionSkillData* skillData =
			motionTabVisible && icon->isVisible() ? getVisibleIconSkillData(icon) : nullptr;
		const bool isManagedEntry = skillData != nullptr && isManagedMotionEntryId(skillData->id);
		if (isManagedEntry)
		{
			// Native Motion slots already know how to render their NSip icon and handle
			// double-click dispatch. Extra overlay widgets only sit above that path and
			// can steal the visual/hit result, so keep them hidden for managed entries.
			overlayIcon->setIconProperties(nullptr);
		}
		else
		{
			overlayIcon->setIconProperties(nullptr);
		}

		overlayCover->setVisible(false);
		overlayIcon->setVisible(false);
	}
}

void MotionEmoteManager::refreshIfVisible(TNTNewCharacterSkillInfoWidget* widget) const noexcept
{
	if (widget == nullptr)
		return;

	const auto currentTab = *reinterpret_cast<const std::uint8_t*>(reinterpret_cast<const std::uint8_t*>(widget) + 0xD8);
	if (currentTab != kMotionTabIndex)
		return;
}

bool MotionEmoteManager::sendMotionEmote(std::int32_t motionId) const noexcept
{
	if (packetManager_ == nullptr)
	{
		Logger::Error("Unable to send Motion emote: PacketManager is unavailable");
		return false;
	}

	const TPlayerObjManager* const playerObjMng = TPlayerObjManager::getNtInstance();
	if (playerObjMng == nullptr || playerObjMng->getCharacterId() <= 0)
	{
		Logger::Error("Unable to send Motion emote: player id is unavailable");
		return false;
	}

	const std::string packet =
		"guri 10 0 " + std::to_string(playerObjMng->getCharacterId()) + " " + std::to_string(motionId);
	packetManager_->Send(packet);
	Logger::Log("Sent Motion emote packet: %s", packet.c_str());
	return true;
}
