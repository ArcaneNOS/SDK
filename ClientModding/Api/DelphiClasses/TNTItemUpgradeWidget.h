#pragma once
#include "TEWCustomFormWidget.h"
#include "TEWCaptionBar.h"
#include "TNTDragIconWidget.h"
#include "TEWButtonWidget.h"
#include "TEWLabel.h"
#pragma pack(push, 1)

// Runtime instance size is 0x1EC (confirmed by vmtInstanceSize diagnostic).
// Field offsets differ between client versions — only a few are confirmed stable.
// Use children-tree search (TLBSWidget::findClasses / recursive traversal)
// to locate child widgets (drag icon slots, buttons, panels, labels) instead
// of relying on field offsets.
class TNTItemUpgradeWidget : public TEWCustomFormWidget
{
public:
	explicit TNTItemUpgradeWidget() {}

	// --- Caption bar (at offset 0xB0, confirmed by runtime diagnostic) ---

	TEWCaptionBar* getCaptionBar() const
	{
		return *reinterpret_cast<TEWCaptionBar* const*>(
			reinterpret_cast<const uint8_t*>(this) + 0xB0);
	}

	void setTitle(wchar_t* text)
	{
		auto* bar = getCaptionBar();
		if (bar != nullptr)
			bar->setText(text);
	}

	// --- Info panel (TEWLabels* at offset 0xC8, confirmed by runtime diagnostic) ---

	void* getInfoPanel() const
	{
		return *reinterpret_cast<void* const*>(
			reinterpret_cast<const uint8_t*>(this) + 0xC8);
	}

protected:
	// TEWCustomFormWidget ends at 0xC4.
	// Known runtime layout (0x1EC total):
	//   0xB0: TEWCaptionBar*          (within TEWCustomFormWidget base padding)
	//   0xC8: TEWLabels*              (info panel)
	//   0xCC-0xD8: 4 untagged ptrs
	//   0xDC-0x1DF: zeros
	//   0x1E0: TEWGraphicButtonWidget*
	//
	// All child widgets (TNTDragIconWidget slots, TEWButtonWidget buttons,
	// TEWCustomPanelWidget panels) are accessible only via the children tree,
	// NOT via instance field offsets.
	char pad_c4[0x1EC - 0xC4];
};
static_assert(sizeof(TNTItemUpgradeWidget) == 0x1EC, "TNTItemUpgradeWidget does not have a size of 0x1EC.");

#pragma pack(pop)
