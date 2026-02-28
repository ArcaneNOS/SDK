#pragma once
#include "TEWControlWidgetEX.h"
#include "../Properties/Graphical/TextStyle.h"
#include "../Properties/Graphical/TextPosition.h"
#pragma pack(push, 1)

// Hatz commented some stuff to be able to get the TextPosition elements inside the array

/* TODO :
* Find unknowns
* Make it possible to configure pxBeforeTextX/Y, x/y
* Rework this class : it is a TEWLabel__s__, so it should be multiple labels (stored in 0x84, as a ptr to another struct)
*/

class TEWLabels : public TEWControlWidgetEX
{
public:
	TEWLabels(TLBSWidget* Parent, Border Border, TextStyle CommonTextStyle, std::vector<std::pair<TextStyle, TextPosition>> texts)
		: TEWControlWidgetEX(ClassSearcher::GetClassInfoFromName("TEWLabels").GetVTable()
		, 0x21, Parent, nullptr, Border)
		, commonTextStyle(CommonTextStyle)
		, textStylePtr(&commonTextStyle) // Does it work ?
		, textPositionArrayPtr(nullptr)
	{
		unknown4 = 0x0f;

		// @TODO
		//pxBeforeTextX = 5;
		//pxBeforeTextY = 5;
		//x = textPosition->x;
		//y = textPosition->y;

		TList<TextStyle> styles = TList<TextStyle>(texts.size());
		TList<TextPosition> positions = TList<TextPosition>(texts.size());

		for (size_t i = 0; i < texts.size(); i++)
		{
			styles.push_back(texts[i].first);
			positions.push_back(texts[i].second);
		}

		textStylePtr = styles.getItems();
		//textPosition = positions.items;
		applyStyle = true;
		nbLines = static_cast<int16_t>(texts.size());
		unknown13 = true;
	}

	void setTextStyle(TextStyle* TextStyle)
	{
		commonTextStyle = *TextStyle;
		textStylePtr = &commonTextStyle;
	}

	//void setTextPosition(TextPosition* TextPosition) { textPosition = TextPosition; }

	TextPosition* getTextPosition(int index)
	{
		if (index < 0 || index >= nbLines) return nullptr;
		if (textPositionArrayPtr == nullptr) return nullptr;

		return &textPositionArrayPtr[index];
	}

	const int16_t getNLines() const { return nbLines; }

protected:
	bool unknown13;						// 0x70 Common with the textPositionBytes 0x00 offset
	char unknown14;						// 0x71
	int16_t nbLines;					// 0x72 Common with the textPositionBytes 0x04 offset + Seems like an int8_t and then an unknown
	bool applyStyle;					// 0x74
	TextStyle commonTextStyle;			// 0x75
	// Maybe a class for those following 4 int16_t. If not, then still use a TextPosition and assign its members to the variables
	int16_t pxBeforeTextX;				// 0x80
	int16_t pxBeforeTextY;				// 0x82
	int16_t x;							// 0x84
	int16_t y;							// 0x86
	TextStyle* textStylePtr;			// 0x88
	TextPosition* textPositionArrayPtr;	// 0x8C Ptr to TextPosition array
};
static_assert(sizeof(TEWLabels) == 0x90, "TEWLabels does not have a size of 0x90.");

#pragma pack(pop)
