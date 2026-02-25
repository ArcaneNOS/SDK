#pragma once
#include "TEWGraphicButtonWidget.h"
#include "../Properties/Graphical/TextStyle.h"
#include "../Properties/Graphical/TextPosition.h"
#pragma pack(push, 1)

// TODO: find unknown values

class TEWButtonWidget : public TEWGraphicButtonWidget
{
public:
	TEWButtonWidget(TLBSWidget* Parent, Border Border, Bgra ButtonBgra, ImageData ButtonImages, ImagePadding ImagePadding, Callback Callback, char Unknown15, int8_t NumberOfState, TextStyle TextStyle, TextPosition TextPosition, int VTable = ClassSearcher::GetClassInfoFromName("TEWButtonWidget").GetVTable())
		: TEWGraphicButtonWidget(Parent, Border, ButtonBgra, ButtonImages, ImagePadding, Callback, Unknown15, NumberOfState, VTable)
	{
		textStyle = TextStyle;
		textPosition = TextPosition;
	}

	void setText(wchar_t* text)
	{
		textPosition.setText(text);
	}

	wchar_t* getText() const { return textPosition.getText(); }
	TextStyle& getTextStyle() { return textStyle; }
	TextPosition& getTextPosition() { return textPosition; }

protected:
	char pad_00E4[8]; //0x00E4
	TextStyle textStyle; //0x00EC
	char pad_00F7[25]; //0x00F7
	TextPosition textPosition; //0x0110
};
static_assert(sizeof(TEWButtonWidget) == 0x120, "TEWButtonWidget does not have a size of 0x120");

#pragma pack(pop)
