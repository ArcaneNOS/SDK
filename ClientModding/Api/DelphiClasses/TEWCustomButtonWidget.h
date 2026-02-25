#pragma once
#include "TEWCustomPanelWidget.h"
#include "../Properties/Logical/Callback.h"
#pragma pack(push, 1)

/* TODO :
* Find unknowns
*/

class TEWCustomButtonWidget : public TEWCustomPanelWidget
{
public:
	TEWCustomButtonWidget(uint32_t VTable, int8_t EvenThing, TLBSWidget* Parent, TLBSWidgetList* Childs, Border Border)
		: TEWCustomPanelWidget(VTable, EvenThing, Parent, Childs, Border)
	{
		makeSound = true;
	}

	[[nodiscard]] Callback getCallback() const { return callback; }
	void setCallback(Callback Callback) { callback = Callback; }

protected:
	char unknown17[4];						// 0x00AC
	bool clickedAndHovered;					// 0x00B0
	bool hovered;							// 0x00B1
	char unknown18[6];						// 0x00B2
	Callback callback;						// 0x00B8
	char unknown19[8];						// 0x00C0
	bool unknown20;							// 0x00C8 Strange behaviour : unknown8 ^= 1 on every click on button, but not when triggered by keyboard
	char unknown21;							// 0x00C9
	bool makeSound;							// 0x00CA
	char unknown23[21];						// 0x00CB some things with a pointer and bool
};
static_assert(sizeof(TEWCustomButtonWidget) == 0x00E0, "TEWCustomButtonWidget does not have a size of 0x00E0.");

#pragma pack(pop)
