#include "ArkWdgWidget.h"

#include "Api/Properties/Graphical/PictureView.h"
#include "Api/Properties/Logical/String.h"
#include "Api/DelphiClasses/TNTNewCharacterStandardInfoWidget.h"
#include "Resolver/AddressBook.h"
#include "Utils/GameModalOverlay.h"
#include "Utils/Logger.h"

#include <cstdint>
#include <Windows.h>

namespace
{
	// Reversed from TNTNewCharacterStandardInfoWidget constructor chain:
	// FUN_0064e264 root width and FUN_0064d420 main content panel border.
	constexpr int kFormWidth = 0x251 / 2;
	constexpr int kFormHeight = 0x1A0;
	constexpr int kMainPanelX = 0x04;
	constexpr int kMainPanelY = 0x20;
	constexpr int kMainPanelWidth = kFormWidth - (kMainPanelX * 2);
	constexpr int kMainPanelHeight = kFormHeight - kMainPanelY - 0x04;

	ArkWdgWidget* gArkWdgInstance = nullptr;

	void __fastcall onArkWdgCloseClicked()
	{
		if (gArkWdgInstance != nullptr)
			gArkWdgInstance->Hide();
	}

	void __fastcall onArkWdgReinforceClicked()
	{
		if (gArkWdgInstance != nullptr)
			gArkWdgInstance->Reinforce();
	}
}

bool ArkWdgWidget::Initialize(TLBSWidget* Parent, PacketManager* packetMng)
{
	if (initialized)
		return true;
	if (Parent == nullptr)
		return false;

	rootParent = Parent;
	this->packetMng = packetMng;
	gArkWdgInstance = this;

	buildLayout(Parent);
	initialized = (form != nullptr);
	if (!initialized)
		Logger::Error("ArkWdgWidget: failed to create window");
	else
		Logger::Log("ArkWdgWidget initialized (form=%p parent=%p)", form, Parent);

	return initialized;
}

void ArkWdgWidget::Show(ArkWdgType type)
{
	if (!initialized || form == nullptr || !isValidType(type))
	{
		Logger::Error(
			"ArkWdgWidget show rejected (initialized=%d form=%p type=%d)",
			initialized ? 1 : 0,
			form,
			static_cast<int>(type));
		return;
	}

	Logger::Log("ArkWdgWidget::Show begin (type=%d form=%p parent=%p)", static_cast<int>(type), form, rootParent);

	currentType = type;
	currentReq = getStaticRequirements(type);

	if (modalInputBlocker != nullptr)
	{
		if (rootParent != nullptr)
			modalInputBlocker->setWidgetSize(
				static_cast<int16_t>(rootParent->getWidth()),
				static_cast<int16_t>(rootParent->getHeight()));
		modalInputBlocker->setVisible(true);
	}

	// Show overlay FIRST — it brings itself to the end of the children list.
	// Then bring our widgets to front AFTER, so they render above the overlay.
	// This matches the game's NPC shop flow (overlay -> bringToFront shop -> bringToFront inventory).
	showGameModalOverlay();

	// Bring form above overlay
	if (rootParent != nullptr)
	{
		rootParent->removeWidget(form);
		rootParent->addWidget(form);
	}
	form->setVisible(true);

	// Bring inventory above overlay and form
	showInventory();

	centerWidgets();

	Logger::Log("ArkWdgWidget::Show: form visible=%d", form->isVisible() ? 1 : 0);
	Logger::Log("ArkWdgWidget shown (type=%d)", static_cast<int>(type));
}

void ArkWdgWidget::Hide()
{
	hideGameModalOverlay();
	hideInventory();
	if (modalInputBlocker != nullptr)
		modalInputBlocker->setVisible(false);
	if (form != nullptr)
		form->setVisible(false);
}

bool ArkWdgWidget::IsVisible() const
{
	return form != nullptr && form->isVisible();
}

void ArkWdgWidget::SetRequirements(const UpgradeRequirements& req)
{
	currentReq = req;
}

void ArkWdgWidget::Reinforce()
{
	Logger::Log(
		"ArkWdg reinforce click: type=%d gold=%d cella=%d gem=%d success=%d fixed=%d fail=%d",
		static_cast<int>(currentType),
		currentReq.gold,
		currentReq.cella,
		currentReq.gem,
		currentReq.successRate,
		currentReq.fixedRate,
		currentReq.failRate);
}

void ArkWdgWidget::buildLayout(TLBSWidget* Parent)
{
	buildMainWindow(Parent);
	if (form == nullptr)
		return;

	buildContent();
	currentReq = getStaticRequirements(currentType);
}

void ArkWdgWidget::buildMainWindow(TLBSWidget* Parent)
{
	int originX = 100;
	int originY = 80;
	if (Parent != nullptr)
	{
		if (Parent->getWidth() > kFormWidth)
			originX = (Parent->getWidth() - kFormWidth) / 2;
		if (Parent->getHeight() > kFormHeight)
			originY = (Parent->getHeight() - kFormHeight) / 2;
	}

	if (Parent != nullptr)
	{
		modalInputBlocker = new TEWCustomPanelWidget(
			Parent,
			Border(0, 0, Parent->getWidth(), Parent->getHeight()),
			ImageData(),
			ImagePadding()
		);
		if (modalInputBlocker != nullptr)
		{
			modalInputBlocker->setVisible(false);
			modalInputBlocker->setMovable(false);
			modalInputBlocker->setLockPositionToScreen(true);
			modalInputBlocker->setLockMargin(0);
			modalInputBlocker->setHandlingClick(true);
			modalInputBlocker->setPanelFillColor(Bgra(0, 0, 0, 0));
			modalInputBlocker->setPanelBorderColor(Bgra(0, 0, 0, 0));
			Parent->addWidget(modalInputBlocker);
		}
	}

	form = new TEWCustomFormWidget(
		Parent,
		Border(static_cast<int16_t>(originX), static_cast<int16_t>(originY), kFormWidth, kFormHeight),
		ImageData(
			1593835577,
			512,
			512,
			new PictureDisplayer({
				PictureView(59, 59, 40, 15),
				PictureView(1, 1, 58, 58),
				PictureView(59, 1, 40, 58),
				PictureView(99, 1, 14, 58),
				PictureView(99, 59, 14, 15),
				PictureView(99, 74, 14, 48),
				PictureView(59, 74, 40, 48),
				PictureView(1, 74, 58, 48),
				PictureView(1, 59, 58, 15),
				})
		),
		ImagePadding(58, kFormWidth - 58 - 14, 14, 58, kFormHeight - 58 - 48, 48)
	);

	if (form == nullptr)
		return;

	if (Parent != nullptr)
		Parent->addWidget(form);

	form->setVisible(false);
	form->setMovable(true);
	form->setLockPositionToScreen(true);
	form->setLockMargin(1);
	form->setPanelFillColor(Bgra(6, 12, 20, 255));
	form->setPanelBorderColor(Bgra(48, 56, 64, 255));

	captionBar = new TEWCaptionBar(
		form,
		Border(0, 0, kFormWidth, 30),
		Bgra(36, 40, 48, 255),
		TextStyle(3, TextShadowOrientation::ShadowRight, Bgra(255, 255, 255, 255), Bgra(63, 63, 63, 255), TextAlignment::CenteredLeft),
		TextPosition(12, 8, kFormWidth - 52, 18, new WString(L"Special scroll upgrade"), true)
	);
	if (captionBar != nullptr)
	{
		captionBar->setVisible(true);
		form->addWidget(captionBar);
	}

	closeBtn = new TEWGraphicButtonWidget(
		form,
		Border(kFormWidth - 27, 7, 20, 21),
		Bgra(255, 255, 255, 255),
		ImageData(
			1593835585,
			512,
			512,
			new PictureDisplayer({
				PictureView(244, 2, 20, 20),
				PictureView(264, 2, 20, 20),
				PictureView(244, 22, 20, 20),
				})
		),
		ImagePadding(),
		Callback(onArkWdgCloseClicked, 0),
		0,
		3
	);
	if (closeBtn != nullptr)
	{
		closeBtn->setVisible(true);
		form->addWidget(closeBtn);
	}
}

void ArkWdgWidget::showInventory()
{
	if (rootParent == nullptr)
		return;

	auto results = rootParent->findClasses(std::string("TNTCharacterInventoryInfoWidget"));
	if (results.empty())
	{
		Logger::Error("ArkWdgWidget: inventory widget not found");
		return;
	}

	inventoryWidget = results[0];
	inventoryWasAlreadyVisible = inventoryWidget->isVisible();

	// Save original position in the children list, then move to the end
	// so the inventory renders above our modal blocker and form.
	inventoryOriginalIndex = rootParent->getChildIndex(inventoryWidget);
	rootParent->removeWidget(inventoryWidget);
	rootParent->addWidget(inventoryWidget);

	inventoryWidget->setVisible(true);
	Logger::Log("ArkWdgWidget: inventory shown (wasAlreadyVisible=%d origIndex=%d)", inventoryWasAlreadyVisible ? 1 : 0, inventoryOriginalIndex);
}

void ArkWdgWidget::hideInventory()
{
	if (inventoryWidget == nullptr)
		return;

	if (!inventoryWasAlreadyVisible)
		inventoryWidget->setVisible(false);

	// Restore inventory to its original position in the children list.
	if (inventoryOriginalIndex >= 0 && rootParent != nullptr)
	{
		rootParent->removeWidget(inventoryWidget);
		rootParent->addWidget(inventoryWidget, static_cast<uint32_t>(inventoryOriginalIndex));
	}

	inventoryWidget = nullptr;
	inventoryWasAlreadyVisible = false;
	inventoryOriginalIndex = -1;
}

void ArkWdgWidget::centerWidgets()
{
	if (rootParent == nullptr || form == nullptr)
		return;

	const int screenW = rootParent->getWidth();
	const int screenH = rootParent->getHeight();
	const int formW = form->getWidth();
	const int formH = form->getHeight();
	constexpr int gap = 10;

	if (inventoryWidget != nullptr)
	{
		const int invW = inventoryWidget->getWidth();
		const int invH = inventoryWidget->getHeight();
		const int totalW = formW + gap + invW;

		const int formX = (screenW - totalW) / 2;
		const int invX = formX + formW + gap;
		const int formY = (screenH - formH) / 2;
		const int invY = (screenH - invH) / 2;

		form->setWidgetPosition(static_cast<int16_t>(formX), static_cast<int16_t>(formY));
		inventoryWidget->setWidgetPosition(static_cast<int16_t>(invX), static_cast<int16_t>(invY));

		Logger::Log("ArkWdgWidget: centered side-by-side (form=%dx%d@%d,%d inv=%dx%d@%d,%d screen=%dx%d)",
			formW, formH, formX, formY, invW, invH, invX, invY, screenW, screenH);
	}
	else
	{
		const int formX = (screenW - formW) / 2;
		const int formY = (screenH - formH) / 2;
		form->setWidgetPosition(static_cast<int16_t>(formX), static_cast<int16_t>(formY));
	}
}

void ArkWdgWidget::showGameModalOverlay()
{
	GameModalOverlay::Show(500, 0x30, 0x20, 0x00, 0x3F);
}

void ArkWdgWidget::hideGameModalOverlay()
{
	GameModalOverlay::Hide();
}

void ArkWdgWidget::buildContent()
{
	contentPanel = new TEWCustomPanelWidget(
		form,
		Border(kMainPanelX, kMainPanelY, kMainPanelWidth, kMainPanelHeight),
		ImageData(
			1593835577,
			512,
			512,
			new PictureDisplayer({
				PictureView(270, 252, 8, 8),
				PictureView(260, 242, 10, 10),
				PictureView(270, 242, 8, 10),
				PictureView(278, 242, 10, 10),
				PictureView(278, 252, 10, 8),
				PictureView(278, 260, 10, 10),
				PictureView(270, 260, 8, 10),
				PictureView(260, 260, 10, 10),
				PictureView(260, 252, 10, 8),
				})
		),
		ImagePadding(10, kMainPanelWidth - 20, 10, 10, kMainPanelHeight - 20, 10)
	);
	if (contentPanel == nullptr)
		return;

	contentPanel->setVisible(true);
	contentPanel->setPanelFillColor(Bgra(8, 14, 22, 255));
	contentPanel->setPanelBorderColor(Bgra(52, 58, 66, 255));
	form->addWidget(contentPanel);

	constexpr int kEquipmentSlotSize = 40;
	constexpr int kEquipmentSlotY = 16;
	const int equipmentSlotX = (kMainPanelWidth - kEquipmentSlotSize) / 2;
	const Border equipmentSlotBorder(
		static_cast<int16_t>(equipmentSlotX),
		static_cast<int16_t>(kEquipmentSlotY),
		static_cast<int16_t>(kEquipmentSlotSize),
		static_cast<int16_t>(kEquipmentSlotSize));

	auto* standardInfo = AddressBook::Get().Get<TNTNewCharacterStandardInfoWidget*>(AddressId::Widget_TNTNewCharacterStandardInfoWidget);
	if (standardInfo != nullptr && standardInfo->weaponIconWidget != nullptr)
	{
		equipmentDropSlot = TObject::deepCopy(standardInfo->weaponIconWidget);
		if (equipmentDropSlot != nullptr)
			equipmentDropSlot->setWidgetBorder(equipmentSlotBorder);
	}

	if (equipmentDropSlot == nullptr)
	{
		// Fallback: still create a native icon control if clone source is unavailable.
		equipmentDropSlot = new TNTIconWidget(contentPanel, equipmentSlotBorder, 0, 0);
	}

	if (equipmentDropSlot != nullptr)
	{
		equipmentDropSlot->setVisible(true);
		equipmentDropSlot->setHandlingClick(true);
		contentPanel->addWidget(equipmentDropSlot);
	}
	else
	{
		Logger::Error("ArkWdgWidget: failed to create equipment drag/drop slot");
	}

	constexpr int kReinforceBtnWidth = 138;
	constexpr int kReinforceBtnHeight = 28;
	const int reinforceBtnX = (kMainPanelWidth - kReinforceBtnWidth) / 2;
	const int reinforceBtnY = kMainPanelHeight - 40;

	reinforceBtn = new TEWButtonWidget(
		contentPanel,
		Border(reinforceBtnX, reinforceBtnY, kReinforceBtnWidth, kReinforceBtnHeight),
		Bgra(255, 255, 255, 255),
		ImageData(
			1593835585,
			512,
			512,
			new PictureDisplayer({
				PictureView(289, 481, 3, 2),
				PictureView(280, 464, 9, 17),
				PictureView(289, 464, 3, 17),
				PictureView(292, 464, 10, 17),
				PictureView(292, 481, 10, 2),
				PictureView(292, 483, 10, 13),
				PictureView(289, 483, 3, 13),
				PictureView(280, 483, 9, 13),
				PictureView(280, 481, 9, 2),
				PictureView(370, 496, 3, 2),
				PictureView(361, 479, 9, 17),
				PictureView(370, 479, 3, 17),
				PictureView(373, 479, 10, 17),
				PictureView(373, 496, 10, 2),
				PictureView(373, 498, 10, 13),
				PictureView(370, 498, 3, 13),
				PictureView(361, 498, 9, 13),
				PictureView(361, 496, 9, 2),
				PictureView(465, 448, 3, 2),
				PictureView(456, 431, 9, 17),
				PictureView(465, 431, 3, 17),
				PictureView(468, 431, 10, 17),
				PictureView(468, 448, 10, 2),
				PictureView(468, 450, 10, 13),
				PictureView(465, 450, 3, 13),
				PictureView(456, 450, 9, 13),
				PictureView(456, 448, 9, 2),
				})
		),
		ImagePadding(9, 119, 10, 17, -2, 13),
		Callback(onArkWdgReinforceClicked, 0),
		5,
		3,
		TextStyle(1, TextShadowOrientation::ShadowAll, Bgra(255, 219, 187, 255), Bgra(198, 82, 16, 255), TextAlignment::CenteredCentered),
		TextPosition(1, 7, 136, 14, new WString(L"Upgrade"), true)
	);
	if (reinforceBtn != nullptr)
	{
		reinforceBtn->setVisible(true);
		contentPanel->addWidget(reinforceBtn);
	}
}

bool ArkWdgWidget::isValidType(ArkWdgType type)
{
	return type == ArkWdgType::UpgradeEq;
}

UpgradeRequirements ArkWdgWidget::getStaticRequirements(ArkWdgType type)
{
	(void)type;
	return UpgradeRequirements{ 500, 20, 1, 1000, 0, 0 };
}
