#pragma once
#include "TEWControlWidget.h"
#include "../Properties/Logical/String.h"
#include "../Properties/Logical/Callback.h"
#include <vector>
#pragma pack(push, 1)

class TEWEditWidget : public TEWControlWidget
{
public:
	static constexpr std::string_view NAME = "TEWEditWidget";

	TEWEditWidget(uint32_t VTable, int8_t EvenThing, TLBSWidget* Parent, TLBSWidgetList* Childs, Border Border)
		: TEWControlWidget(VTable, EvenThing, Parent, Childs, Border)
		, textBgra(255, 255, 255, 255)
		, selectionBgra(255, 255, 255, 255)
		, buffer(nullptr)
	{}

	TEWEditWidget(TLBSWidget* Parent, Border Border, int FontStyle, Bgra TextBgra, Bgra SelectionBgra, std::vector<Callback> cbs)
		: TEWControlWidget(ClassSearcher::GetClassInfoFromName("TEWEditWidget").GetVTable()
		, 0x39, Parent, nullptr, Border)
		, fontStyle(FontStyle)
		, textBgra(TextBgra)
		, selectionBgra(SelectionBgra)
		, buffer(nullptr)
	{
		isHandlingClick = true;

		for (size_t i = 0; i < cbs.size() && i < 4; i++)
		{
			callbacks[i] = cbs[i];
		}
	}

	WString* getText() const { return buffer; }
	Callback getOnKeyPressCallback() { return onKeyPress; }

protected:
	WString* buffer;						// 0x70
	char unknown13[4];						// 0x74 something with text (got out of memory and asian character appeared)
	char unknown14[4];						// 0x78 used for ctrl+clic on item for ALL chat (speaker), as a packet completion : 2 46 (inventory type, cell)
	char unknown15[4];						// 0x7C used to store only text before item_name (without the "{item_name}" when using ctrl+click item)
	int32_t textCursorPosition;				// 0x80
	int32_t pxBeforeTextCursor;				// 0x84
	int32_t textPadding;					// 0x88 < 0 : pads to the right, > 0 : pads to the left
	int32_t numberCharactersSelected;		// 0x8C < 0 : textCursor is on the left, > 0 : textCursor is on the right
	uint32_t lastTimeTextCursorBlinked;		// 0x90
	char unknown16[5 * 4];					// 0x94
	Callback onKeyPress;					// 0xA8
	Callback callbacks[3];					// 0xB0
	char unknown17[3 * sizeof(Callback)];	// 0xC8 Probably 3 others callback
	int8_t fontStyle;						// 0xE0
	char unknown18;							// 0xE1
	Bgra textBgra;							// 0xE2
	Bgra selectionBgra;						// 0xE6
	char unknown19[2];						// 0xEA
};
static_assert(sizeof(TEWEditWidget) == 0xEC, "TEWEditWidget does not have a size of 0xEC.");

#pragma pack(pop)
