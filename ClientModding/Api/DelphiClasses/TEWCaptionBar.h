#pragma once
#include "TEWParentMoveWidget.h"
#include "../Properties/Graphical/TextPosition.h"
#include "../Properties/Graphical/TextStyle.h"
#include "../Properties/Logical/String.h"
#pragma pack(push, 1)

class TEWCaptionBar : public TEWParentMoveWidget
{
public:
	TEWCaptionBar(TLBSWidget* Parent, Border Border, Bgra Bgra, TextStyle TextStyle, TextPosition TextPosition, GhostBorder GhostBorder = GhostBorder())
		: TEWParentMoveWidget(ClassSearcher::GetClassInfoFromName("TEWCaptionBar").GetVTable()
		, 0x1, Parent, nullptr, Border)
		, textStyle(TextStyle)
		, textPosition(TextPosition)
	{
		unknown4 = 0x2;
		canMove = true;
		shouldStayInParentBorder = true;
		isHandlingClick = true;

		ghostBorder = GhostBorder;
	}

	void setText(wchar_t* text) { textPosition.setText(text); }

protected:
	int16_t unknown15;					// 0x80
	bool unknown16;						// 0x82 strange behaviour on right click (seems to freeze the parent)
	bool unknown17;						// 0x83
	char unknown18[26];					// 0x84
	TextStyle textStyle;				// 0x9E
	char unknown19[3];					// 0xA9
	TextPosition textPosition;			// 0xAC
};
static_assert(sizeof(TEWCaptionBar) == 0xBC, "TEWCaptionBar does not have a size of 0xBC.");

#pragma pack(pop)
