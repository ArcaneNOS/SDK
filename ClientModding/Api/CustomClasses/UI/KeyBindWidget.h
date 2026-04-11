#pragma once
#include "KeyBindManager.h"
#include "../../DelphiClasses/TEWCustomFormWidget.h"
#include "../../DelphiClasses/TEWButtonWidget.h"
#include "../../DelphiClasses/TEWGraphicButtonWidget.h"
#include "../../DelphiClasses/TEWLabel.h"
#include "../../DelphiClasses/TEWScrollBar.h"
#include <string>
#include <vector>

/**
 * @brief Custom key bind widget.
 */
class KeyBindWidget : public TEWCustomFormWidget
{
public:
	KeyBindWidget(KeyBindWidget& other) = delete;
	void operator=(const KeyBindWidget& other) = delete;
	static KeyBindWidget& getInstance();

	static void __fastcall show();
	static void __fastcall close();

private:
	enum class TabPage
	{
		General,
		Quicklist,
		Mates,
		Emotes,
	};

	KeyBindWidget();

	void makeTabBar();
	void makeTitle();
	void makeCloseButton();
	void makeScrollBar();
	void makeCenterPanel();
	void makeContentWidgets();
	void setActiveTab(TabPage tab);
	void refreshContent();
	void refreshSkullSection();
	void setStatusText(const std::wstring& text);

	static void __fastcall on_generalTabButton_clicked();
	static void __fastcall on_quicklistTabButton_clicked();
	static void __fastcall on_matesTabButton_clicked();
	static void __fastcall on_emotesTabButton_clicked();
	static void __fastcall on_skullBindButton_clicked();
	static void __fastcall on_skullTestButton_clicked();
	static void __fastcall on_closeButton_clicked();

private:
	// Tab bar
	TEWGraphicButtonWidget* generalTabButton;
	TEWGraphicButtonWidget* quicklistTabButton;
	TEWGraphicButtonWidget* matesTabButton;
	TEWGraphicButtonWidget* emotesTabButton;

	// Close window button
	TEWGraphicButtonWidget* closeButton;

	// Title
	TEWLabel* titleLabel;

	// Scrollbar
	TEWScrollBar* scrollBar;

	// Center panel
	TEWCustomPanelWidget* centerPanel;
	TabPage activeTab{ TabPage::Emotes };

	TEWLabel* contentTitleLabel;
	TEWLabel* contentDescriptionLabel;
	TEWLabel* skullTitleLabel;
	TEWLabel* skullBindValueLabel;
	TEWLabel* skullHintLabel;
	TEWLabel* statusLabel;
	TEWButtonWidget* skullBindButton;
	TEWButtonWidget* skullTestButton;

	std::wstring statusText;
	std::vector<uint8_t> contentTitleStorage;
	std::vector<uint8_t> contentDescriptionStorage;
	std::vector<uint8_t> skullBindValueStorage;
	std::vector<uint8_t> skullHintStorage;
	std::vector<uint8_t> statusStorage;
	std::vector<uint8_t> skullBindButtonTextStorage;
	std::vector<uint8_t> skullTestButtonTextStorage;
};
