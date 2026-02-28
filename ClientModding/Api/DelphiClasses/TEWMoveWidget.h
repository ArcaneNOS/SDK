#pragma once
#include "TEWControlWidgetEvent.h"
#pragma pack(push, 1)

/* TODO :
* Find those 16 unknowns bytes (0x78)
*/

class TEWMoveWidget : public TEWControlWidgetEvent
{
public:
	explicit TEWMoveWidget() {} // Allows deep copy
	TEWMoveWidget(int VTable, int8_t EvenThing, TLBSWidget* Parent, TLBSWidgetList* Childs, Border Border)
		: TEWControlWidgetEvent(VTable, EvenThing, Parent, Childs, Border)
	{

	}

	void setMovable(bool value) { isMovable = value; }

	void setLockPositionToScreen(bool value) { lockPositionToScreen = value; }

	void setLockMargin(int16_t margin)
	{
		lockLeftMargin = margin;
		lockRightMargin = margin;
		lockTopMargin = margin;
		lockBotMargin = margin;
	}

protected:
	int8_t isBeingDragged; //0x0078
	uint16_t clickPositionX; //0x0079
	uint16_t clickPositionY; //0x007B
	bool isMovable; //0x007D
	bool lockPositionToScreen; //0x007E holds wether the widget can get out of the screen or not
	char pad_007F; //0x007F
	int16_t lockLeftMargin; //0x0080 these variables hold how many pixels the widget can go outside the screen
	int16_t lockTopMargin; //0x0082
	int16_t lockRightMargin; //0x0084
	int16_t lockBotMargin; //0x0086

	// Nonee stuff
	// 0x7F seems to be opaque or something like that, it avoid displaying on != 0 for TEWCustomPanelWidget
	// 0x87 if 1 : apply following color if 2 : add the shadow on bottom, etc
};
static_assert(sizeof(TEWMoveWidget) == 0x88, "TEWMoveWidget does not have a size of 0x88.");

#pragma pack(pop)
