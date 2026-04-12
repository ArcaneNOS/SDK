#include "KeyBindWidget.h"
#include "../Wrappers/Widgets/NewCharacterStandardInfoWidget.h"
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace
{
	constexpr int WIDTH = 400;
	constexpr int HEIGHT = 500;
	constexpr int CONTENT_WIDTH = 330;
	constexpr int BUTTON_WIDTH = 148;
	constexpr int BUTTON_HEIGHT = 28;

	wchar_t* storeDelphiWideText(std::vector<uint8_t>& storage, std::wstring_view text)
	{
		const uint32_t byteLength = static_cast<uint32_t>(text.size() * sizeof(wchar_t));
		storage.resize(sizeof(uint32_t) * 2 + byteLength + sizeof(wchar_t));

		const uint32_t refCount = 1;
		std::memcpy(storage.data(), &refCount, sizeof(refCount));
		std::memcpy(storage.data() + sizeof(refCount), &byteLength, sizeof(byteLength));
		if (byteLength != 0)
		{
			std::memcpy(storage.data() + sizeof(uint32_t) * 2, text.data(), byteLength);
		}

		auto* textPointer = reinterpret_cast<wchar_t*>(storage.data() + sizeof(uint32_t) * 2);
		textPointer[text.size()] = L'\0';
		return textPointer;
	}

	std::wstring formatModifier(KeyModifier modifier)
	{
		switch (modifier)
		{
		case KeyModifier::SHIFT:
			return L"SHIFT";
		case KeyModifier::ALT:
			return L"ALT";
		case KeyModifier::ALTSHIFT:
			return L"ALT+SHIFT";
		case KeyModifier::CTRL:
			return L"CTRL";
		case KeyModifier::CTRLSHIFT:
			return L"CTRL+SHIFT";
		case KeyModifier::CTRLALT:
			return L"CTRL+ALT";
		case KeyModifier::CTRLALTSHIFT:
			return L"CTRL+ALT+SHIFT";
		default:
			return L"";
		}
	}

	std::wstring formatKeyCode(KeyCode keyCode)
	{
		switch (keyCode)
		{
		case KeyCode::ENTER:
			return L"ENTER";
		case KeyCode::TAB:
			return L"TAB";
		case KeyCode::SPACE:
			return L"SPACE";
		case KeyCode::ESC:
			return L"ESC";
		case KeyCode::COMMA:
			return L"COMMA";
		case KeyCode::MINUS:
			return L"MINUS";
		case KeyCode::_0:
			return L"0";
		case KeyCode::_1:
			return L"1";
		case KeyCode::_2:
			return L"2";
		case KeyCode::_3:
			return L"3";
		case KeyCode::_4:
			return L"4";
		case KeyCode::_5:
			return L"5";
		case KeyCode::_6:
			return L"6";
		case KeyCode::_7:
			return L"7";
		case KeyCode::_8:
			return L"8";
		case KeyCode::_9:
			return L"9";
		case KeyCode::A:
			return L"A";
		case KeyCode::B:
			return L"B";
		case KeyCode::C:
			return L"C";
		case KeyCode::D:
			return L"D";
		case KeyCode::E:
			return L"E";
		case KeyCode::F:
			return L"F";
		case KeyCode::G:
			return L"G";
		case KeyCode::H:
			return L"H";
		case KeyCode::I:
			return L"I";
		case KeyCode::J:
			return L"J";
		case KeyCode::K:
			return L"K";
		case KeyCode::L:
			return L"L";
		case KeyCode::M:
			return L"M";
		case KeyCode::N:
			return L"N";
		case KeyCode::O:
			return L"O";
		case KeyCode::P:
			return L"P";
		case KeyCode::Q:
			return L"Q";
		case KeyCode::R:
			return L"R";
		case KeyCode::S:
			return L"S";
		case KeyCode::T:
			return L"T";
		case KeyCode::U:
			return L"U";
		case KeyCode::V:
			return L"V";
		case KeyCode::W:
			return L"W";
		case KeyCode::X:
			return L"X";
		case KeyCode::Y:
			return L"Y";
		case KeyCode::Z:
			return L"Z";
		case KeyCode::F1:
			return L"F1";
		case KeyCode::F2:
			return L"F2";
		case KeyCode::F3:
			return L"F3";
		case KeyCode::F4:
			return L"F4";
		case KeyCode::F5:
			return L"F5";
		case KeyCode::F6:
			return L"F6";
		case KeyCode::F7:
			return L"F7";
		case KeyCode::F8:
			return L"F8";
		case KeyCode::F9:
			return L"F9";
		case KeyCode::F10:
			return L"F10";
		case KeyCode::F11:
			return L"F11";
		case KeyCode::F12:
			return L"F12";
		default:
			return L"UNBOUND";
		}
	}

	std::wstring formatKeyBind(const KeyBind& keyBind)
	{
		const std::wstring modifier = formatModifier(keyBind.second);
		const std::wstring keyCode = formatKeyCode(keyBind.first);
		if (modifier.empty())
		{
			return keyCode;
		}

		return modifier + L"+" + keyCode;
	}

	ImageData makeSmallButtonImage()
	{
		return ImageData(
			1593835568,
			512,
			512,
			new PictureDisplayer({
				PictureView(269, 272, 9, 17),
				PictureView(278, 272, 4, 17),
				PictureView(265, 272, 4, 17),
				PictureView(287, 272, 9, 17),
				PictureView(296, 272, 4, 17),
				PictureView(283, 272, 4, 17),
				PictureView(305, 272, 9, 17),
				PictureView(314, 272, 4, 17),
				PictureView(301, 272, 4, 17),
				}));
	}
}

KeyBindWidget& KeyBindWidget::getInstance()
{
	static KeyBindWidget instance;
	return instance;
}

void KeyBindWidget::show()
{
	KeyBindWidget& widget = KeyBindWidget::getInstance();
	widget.setActiveTab(TabPage::Emotes);
	widget.setVisible(true);
}

void KeyBindWidget::close()
{
	KeyBindManager::getInstance().cancelSkullEmoteCapture();
	KeyBindWidget& widget = KeyBindWidget::getInstance();
	widget.setStatusText(L"");
	widget.refreshSkullSection();
	widget.setVisible(false);
}

KeyBindWidget::KeyBindWidget()
	: TEWCustomFormWidget(
		(TLBSWidget*)NewCharacterStandardInfoWidget::getInstance().getGameRootWidget(),
		Border(300, 50, WIDTH, HEIGHT),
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
		ImagePadding(
			58,
			WIDTH - 58 - 14,
			14,
			58,
			HEIGHT - 58 - 48,
			48
		))
{
	printf("Key Bind Widget = %p\n", this);

	// Main widget
	parent->addWidget(this);
	setVisible(false);
	setMovable(true);
	setLockPositionToScreen(true);
	setLockMargin(1);

	makeTabBar();
	makeTitle();
	makeCloseButton();
	makeCenterPanel();
	makeScrollBar();
	makeContentWidgets();
	setActiveTab(TabPage::Emotes);
}

void KeyBindWidget::makeTabBar()
{
	// Create tab buttons
	const int tabButtonWidgetStartX = 8;
	const int tabButtonHeight = 38;
	const int tabButtonWidgetStartY = HEIGHT - tabButtonHeight - 10;
	const int tabButtonWidth = (WIDTH - tabButtonWidgetStartX * 3) / 4;

	ImageData tabImageData(
		1593835585,
		512,
		512,
		new PictureDisplayer({
			PictureView(131, 249, 129, 36),
			PictureView(1, 249, 129, 36)
			})
	);


	// General tab button
	generalTabButton = new TEWGraphicButtonWidget(
		this,
		Border(tabButtonWidgetStartX, tabButtonWidgetStartY, tabButtonWidth, tabButtonHeight),
		Bgra(255, 255, 255, 255),
		tabImageData,
		ImagePadding(),
		Callback(on_generalTabButton_clicked, 0),
		0,
		2
	);

	TEWLabel* generalTabLabel = new TEWLabel(
		generalTabButton,
		Border(0, 0, tabButtonWidth, tabButtonHeight),
		TextStyle(2, TextShadowOrientation::ShadowNone, Bgra(196, 199, 197, 255), Bgra(0, 0, 0, 255), TextAlignment::CenteredCentered),
		TextPosition(5, 11, 81, 16, new WString(L"General"), true)
	);

	generalTabLabel->setVisible(true);
	generalTabButton->addWidget(generalTabLabel);
	generalTabButton->setVisible(true);
	addWidget(generalTabButton);

	// Quicklist tab button
	quicklistTabButton = new TEWGraphicButtonWidget(
		this,
		Border(tabButtonWidgetStartX + tabButtonWidth, tabButtonWidgetStartY, tabButtonWidth, tabButtonHeight),
		Bgra(255, 255, 255, 255),
		tabImageData,
		ImagePadding(),
		Callback(on_quicklistTabButton_clicked, 0),
		0,
		2
	);

	TEWLabel* quicklistTabLabel = new TEWLabel(
		quicklistTabButton,
		Border(0, 0, tabButtonWidth, tabButtonHeight),
		TextStyle(2, TextShadowOrientation::ShadowNone, Bgra(196, 199, 197, 255), Bgra(0, 0, 0, 255), TextAlignment::CenteredCentered),
		TextPosition(5, 11, 81, 16, new WString(L"Quicklist"), true)
	);

	quicklistTabLabel->setVisible(true);
	quicklistTabButton->addWidget(quicklistTabLabel);
	quicklistTabButton->setVisible(true);
	addWidget(quicklistTabButton);

	// Mates tab button
	matesTabButton = new TEWGraphicButtonWidget(
		this,
		Border(tabButtonWidgetStartX + tabButtonWidth * 2, tabButtonWidgetStartY, tabButtonWidth, tabButtonHeight),
		Bgra(255, 255, 255, 255),
		tabImageData,
		ImagePadding(),
		Callback(on_matesTabButton_clicked, 0),
		0,
		2
	);

	TEWLabel* matesTabLabel = new TEWLabel(
		matesTabButton,
		Border(0, 0, tabButtonWidth, tabButtonHeight),
		TextStyle(2, TextShadowOrientation::ShadowNone, Bgra(196, 199, 197, 255), Bgra(0, 0, 0, 255), TextAlignment::CenteredCentered),
		TextPosition(5, 11, 81, 16, new WString(L"Mates"), true)
	);

	matesTabLabel->setVisible(true);
	matesTabButton->addWidget(matesTabLabel);
	matesTabButton->setVisible(true);
	addWidget(matesTabButton);

	// Emotes tab button
	emotesTabButton = new TEWGraphicButtonWidget(
		this,
		Border(tabButtonWidgetStartX + tabButtonWidth * 3, tabButtonWidgetStartY, tabButtonWidth, tabButtonHeight),
		Bgra(255, 255, 255, 255),
		tabImageData,
		ImagePadding(),
		Callback(on_emotesTabButton_clicked, 0),
		0,
		2
	);

	TEWLabel* emotesTabLabel = new TEWLabel(
		emotesTabButton,
		Border(0, 0, tabButtonWidth, tabButtonHeight),
		TextStyle(2, TextShadowOrientation::ShadowNone, Bgra(196, 199, 197, 255), Bgra(0, 0, 0, 255), TextAlignment::CenteredCentered),
		TextPosition(5, 11, 81, 16, new WString(L"Emotes"), true)
	);

	emotesTabLabel->setVisible(true);
	emotesTabButton->addWidget(emotesTabLabel);
	emotesTabButton->setVisible(true);
	addWidget(emotesTabButton);
}

void KeyBindWidget::makeTitle()
{
	titleLabel = new TEWLabel(
		this,
		Border(0, 0, WIDTH, 30),
		TextStyle(3, TextShadowOrientation::ShadowRight, Bgra(255, 255, 255, 255), Bgra(63, 63, 63, 255), TextAlignment::CenteredLeft),
		TextPosition(10, 16, WIDTH, 0, new WString(L"Keybinds"), true)
	);

	titleLabel->setVisible(true);
	addWidget(titleLabel);
}

void KeyBindWidget::makeCloseButton()
{
	int closeButtonWidth = 20;
	int closeButtonHeight = 21;

	closeButton = new TEWGraphicButtonWidget(
		this,
		Border(WIDTH - closeButtonWidth - 7, 7, closeButtonWidth, closeButtonHeight),
		Bgra(255, 255, 255, 255),
		ImageData(1593835585, 512, 512, new PictureDisplayer({
			PictureView(244, 2, 20, 20),
			PictureView(264, 2, 20, 20),
			PictureView(244, 22, 20, 20)
			})),
		ImagePadding(),
		Callback(on_closeButton_clicked, 0),
		0,
		3
	);

	closeButton->setVisible(true);
	addWidget(closeButton);
}

void KeyBindWidget::makeScrollBar()
{
	TEWScrollBarThumb* scrollThumb = new TEWScrollBarThumb(
		nullptr,
		Border(0, 0, 17, 198),
		ImageData(1593835568, 512, 512, new PictureDisplayer({
			PictureView(476, 361, 17, 7),
			PictureView(476, 356, 17, 5),
			PictureView(476, 368, 17, 6)
			})),
		ImagePadding(0, 17, 0, 5, 187, 6)
	);
	scrollThumb->setVisible(true);
	scrollThumb->setHandlingClick(true);

	TEWScrollBarTrack* scroller = new TEWScrollBarTrack(
		nullptr,
		Border(0, 18, 17, 400),
		ImageData(1593835568, 512, 512, new PictureDisplayer({
			PictureView(507, 401, 3, 1),
			PictureView(506, 400, 1, 1),
			PictureView(507, 400, 3, 1),
			PictureView(510, 400, 1, 1),
			PictureView(510, 401, 1, 1),
			PictureView(510, 402, 1, 1),
			PictureView(507, 402, 3, 1),
			PictureView(506, 402, 1 ,1),
			PictureView(506, 401, 1, 1)
			})),
		ImagePadding(1, 15, 1, 1, 398, 1),
		Callback(0, 0),
		scrollThumb
	);
	scroller->setVisible(true);
	scroller->setHandlingClick(true);

	TEWGraphicButtonWidget* topButton = new TEWGraphicButtonWidget(
		nullptr,
		Border(0, 0, 17, 18),
		Bgra(255, 255, 255, 255),
		ImageData(1593835568, 512, 512, new PictureDisplayer({ PictureView(476, 332, 17, 18) })),
		ImagePadding(),
		Callback(0, 0),
		0,
		1
	);
	topButton->setVisible(true);
	topButton->setHandlingClick(true);

	TEWGraphicButtonWidget* botButton = new TEWGraphicButtonWidget(
		nullptr,
		Border(0, 388, 17, 18),
		Bgra(255, 255, 255, 255),
		ImageData(1593835568, 512, 512, new PictureDisplayer({ PictureView(476, 381, 17, 18) })),
		ImagePadding(),
		Callback(0, 0),
		0,
		1
	);

	botButton->setVisible(true);
	botButton->setHandlingClick(true);

	scrollBar = new TEWScrollBar(
		this,
		Border(centerPanel->getWidth() - 20, 1, 17, centerPanel->getHeight() - 1),
		Callback(0, 0),
		scroller,
		topButton,
		botButton
	);
	printf("Scroll bar : %p\n", scrollBar);

	scrollBar->setVisible(true);
	scrollBar->setHandlingClick(true);
	centerPanel->addWidget(scrollBar);
	//addWidget(scrollBar);
}

void KeyBindWidget::makeCenterPanel()
{
	centerPanel = new TEWCustomPanelWidget(
		this,
		Border(13, 43, 373, 407),
		ImageData(1593835577, 512, 512, new PictureDisplayer({
			PictureView(270, 252, 8, 8),
			PictureView(260, 242, 10, 10),
			PictureView(270, 242, 8, 10),
			PictureView(278, 242, 10, 10),
			PictureView(278, 252, 10, 8),
			PictureView(278, 260, 10, 10),
			PictureView(270, 260, 8, 10),
			PictureView(260, 260, 10, 10),
			PictureView(260, 252, 10, 8)
			})),
		ImagePadding(10, 353, 10, 10, 387, 10)
	);
	centerPanel->setVisible(true);
	centerPanel->setHandlingClick(true);
	addWidget(centerPanel);
}

void KeyBindWidget::makeContentWidgets()
{
	contentTitleLabel = new TEWLabel(
		centerPanel,
		Border(16, 16, CONTENT_WIDTH, 18),
		TextStyle(2, TextShadowOrientation::ShadowNone, Bgra(255, 219, 187, 255), Bgra(0, 0, 0, 255), TextAlignment::TopLeft),
		TextPosition(0, 0, CONTENT_WIDTH, 18, new WString(L"Emotes"), true)
	);

	contentDescriptionLabel = new TEWLabel(
		centerPanel,
		Border(16, 42, CONTENT_WIDTH, 64),
		TextStyle(1, TextShadowOrientation::ShadowBottomRight, Bgra(196, 199, 197, 255), Bgra(0, 0, 0, 255), TextAlignment::TopLeft),
		TextPosition(0, 0, CONTENT_WIDTH, 64, new WString(L""), true)
	);

	skullTitleLabel = new TEWLabel(
		centerPanel,
		Border(16, 132, CONTENT_WIDTH, 18),
		TextStyle(2, TextShadowOrientation::ShadowNone, Bgra(255, 255, 255, 255), Bgra(0, 0, 0, 255), TextAlignment::TopLeft),
		TextPosition(0, 0, CONTENT_WIDTH, 18, new WString(L"Skull Emote"), true)
	);

	skullBindValueLabel = new TEWLabel(
		centerPanel,
		Border(16, 162, CONTENT_WIDTH, 18),
		TextStyle(2, TextShadowOrientation::ShadowNone, Bgra(4, 242, 177, 255), Bgra(0, 0, 0, 255), TextAlignment::TopLeft),
		TextPosition(0, 0, CONTENT_WIDTH, 18, new WString(L""), true)
	);

	skullHintLabel = new TEWLabel(
		centerPanel,
		Border(16, 188, CONTENT_WIDTH, 44),
		TextStyle(1, TextShadowOrientation::ShadowBottomRight, Bgra(196, 199, 197, 255), Bgra(0, 0, 0, 255), TextAlignment::TopLeft),
		TextPosition(0, 0, CONTENT_WIDTH, 44, new WString(L""), true)
	);

	skullBindButton = new TEWButtonWidget(
		centerPanel,
		Border(16, 248, BUTTON_WIDTH, BUTTON_HEIGHT),
		Bgra(255, 255, 255, 255),
		makeSmallButtonImage(),
		ImagePadding(4, BUTTON_WIDTH - 8, 4, 0, BUTTON_HEIGHT, 0),
		Callback(on_skullBindButton_clicked, 0),
		4,
		3,
		TextStyle(1, TextShadowOrientation::ShadowBottomRight, Bgra(4, 242, 177, 255), Bgra(0, 0, 0, 255), TextAlignment::CenteredCentered),
		TextPosition(3, 1, BUTTON_WIDTH - 4, BUTTON_HEIGHT, new WString(L"Capture key"), true)
	);

	skullTestButton = new TEWButtonWidget(
		centerPanel,
		Border(176, 248, BUTTON_WIDTH, BUTTON_HEIGHT),
		Bgra(255, 255, 255, 255),
		makeSmallButtonImage(),
		ImagePadding(4, BUTTON_WIDTH - 8, 4, 0, BUTTON_HEIGHT, 0),
		Callback(on_skullTestButton_clicked, 0),
		4,
		3,
		TextStyle(1, TextShadowOrientation::ShadowBottomRight, Bgra(4, 242, 177, 255), Bgra(0, 0, 0, 255), TextAlignment::CenteredCentered),
		TextPosition(3, 1, BUTTON_WIDTH - 4, BUTTON_HEIGHT, new WString(L"Send now"), true)
	);

	statusLabel = new TEWLabel(
		centerPanel,
		Border(16, 292, CONTENT_WIDTH, 44),
		TextStyle(1, TextShadowOrientation::ShadowBottomRight, Bgra(255, 219, 187, 255), Bgra(0, 0, 0, 255), TextAlignment::TopLeft),
		TextPosition(0, 0, CONTENT_WIDTH, 44, new WString(L""), true)
	);

	contentTitleLabel->setVisible(true);
	contentDescriptionLabel->setVisible(true);
	skullTitleLabel->setVisible(true);
	skullBindValueLabel->setVisible(true);
	skullHintLabel->setVisible(true);
	skullBindButton->setVisible(true);
	skullTestButton->setVisible(true);
	statusLabel->setVisible(true);

	centerPanel->addWidget(contentTitleLabel);
	centerPanel->addWidget(contentDescriptionLabel);
	centerPanel->addWidget(skullTitleLabel);
	centerPanel->addWidget(skullBindValueLabel);
	centerPanel->addWidget(skullHintLabel);
	centerPanel->addWidget(skullBindButton);
	centerPanel->addWidget(skullTestButton);
	centerPanel->addWidget(statusLabel);
}

void KeyBindWidget::setActiveTab(TabPage tab)
{
	if (activeTab != tab && activeTab == TabPage::Emotes)
	{
		KeyBindManager::getInstance().cancelSkullEmoteCapture();
	}

	activeTab = tab;
	refreshContent();
}

void KeyBindWidget::refreshContent()
{
	std::wstring title;
	std::wstring description;
	const bool isEmotesTab = activeTab == TabPage::Emotes;

	switch (activeTab)
	{
	case TabPage::General:
		title = L"General";
		description = L"Native remaps still live in KeyBindManager.\nThis page is ready for future custom shortcuts.";
		break;
	case TabPage::Quicklist:
		title = L"Quicklist";
		description = L"Quicklist keys still use the stock client flow.\nWe can add injected quickslot actions here later if needed.";
		break;
	case TabPage::Mates:
		title = L"Mates";
		description = L"Mate shortcuts can reuse the same custom-action path as Skull.\nNothing extra is wired yet.";
		break;
	default:
		title = L"Emotes";
		description = L"Custom emotes bypass the hardcoded 28-stock wheel\nand call the extra guri 10 family directly.";
		break;
	}

	contentTitleLabel->setText(storeDelphiWideText(contentTitleStorage, title));
	contentDescriptionLabel->setText(storeDelphiWideText(contentDescriptionStorage, description));

	skullTitleLabel->setVisible(isEmotesTab);
	skullBindValueLabel->setVisible(isEmotesTab);
	skullHintLabel->setVisible(isEmotesTab);
	skullBindButton->setVisible(isEmotesTab);
	skullTestButton->setVisible(isEmotesTab);
	statusLabel->setVisible(isEmotesTab);

	if (isEmotesTab)
	{
		refreshSkullSection();
	}
}

void KeyBindWidget::refreshSkullSection()
{
	KeyBindManager& keyBindManager = KeyBindManager::getInstance();
	const std::wstring bindText = L"Current shortcut: " + formatKeyBind(keyBindManager.getSkullEmoteKey());
	const std::wstring hintText = L"Motion slot 9000 uses a native-style NSip icon.\nUse the shortcut above or double-click the Motion slot to cast it.";
	const std::wstring bindButtonText = keyBindManager.isCapturingSkullEmote() ? L"Press a key..." : L"Capture key";

	skullBindValueLabel->setText(storeDelphiWideText(skullBindValueStorage, bindText));
	skullHintLabel->setText(storeDelphiWideText(skullHintStorage, hintText));
	skullBindButton->setText(storeDelphiWideText(skullBindButtonTextStorage, bindButtonText));
	skullTestButton->setText(storeDelphiWideText(skullTestButtonTextStorage, L"Send now"));
	statusLabel->setText(storeDelphiWideText(statusStorage, statusText));
}

void KeyBindWidget::setStatusText(const std::wstring& text)
{
	statusText = text;
	if (statusLabel != nullptr)
	{
		statusLabel->setText(storeDelphiWideText(statusStorage, statusText));
	}
}

void __fastcall KeyBindWidget::on_generalTabButton_clicked()
{
	KeyBindWidget::getInstance().setActiveTab(TabPage::General);
}

void __fastcall KeyBindWidget::on_quicklistTabButton_clicked()
{
	KeyBindWidget::getInstance().setActiveTab(TabPage::Quicklist);
}

void __fastcall KeyBindWidget::on_matesTabButton_clicked()
{
	KeyBindWidget::getInstance().setActiveTab(TabPage::Mates);
}

void __fastcall KeyBindWidget::on_emotesTabButton_clicked()
{
	KeyBindWidget::getInstance().setActiveTab(TabPage::Emotes);
}

void __fastcall KeyBindWidget::on_skullBindButton_clicked()
{
	KeyBindWidget& widget = KeyBindWidget::getInstance();
	KeyBindManager& keyBindManager = KeyBindManager::getInstance();

	if (keyBindManager.isCapturingSkullEmote())
	{
		keyBindManager.cancelSkullEmoteCapture();
		widget.setStatusText(L"Skull shortcut capture cancelled.");
		widget.refreshSkullSection();
		return;
	}

	keyBindManager.beginSkullEmoteCapture([](const KeyBind&)
		{
			KeyBindWidget& widget = KeyBindWidget::getInstance();
			widget.setStatusText(L"Skull shortcut saved. If it overlaps a stock shortcut, Skull takes priority.");
			widget.refreshSkullSection();
		});

	widget.setStatusText(L"Press the new Skull shortcut now.");
	widget.refreshSkullSection();
}

void __fastcall KeyBindWidget::on_skullTestButton_clicked()
{
	KeyBindManager::getInstance().triggerSkullEmote();
	KeyBindWidget::getInstance().setStatusText(L"Triggered the Skull emote action.");
}

void __fastcall KeyBindWidget::on_closeButton_clicked()
{
	close();
}
