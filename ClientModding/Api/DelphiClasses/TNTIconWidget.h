#pragma once
#include "TEWControlWidgetEvent.h"
#include "../Properties/Graphical/Border.h"
#include "../Properties/Graphical/IconProperties.h"
#include <cstring>
#pragma pack(push, 1)

/* TODO :
* Find unknowns
* Find ImageProperties real structure
* 0x78, 0x90, 0x98 are callbacks
*/

class TNTIconWidget : public TEWControlWidgetEvent
{
public:
	explicit TNTIconWidget() {} // Allows deep copy

	// Delphi zeroes all object memory before running constructors.
	// C++ operator new does not, so unknown fields get garbage.
	static void* operator new(size_t size)
	{
		void* p = ::operator new(size);
		std::memset(p, 0, size);
		return p;
	}
	static void operator delete(void* p) { ::operator delete(p); }

	TNTIconWidget(uint32_t VTable, int8_t EvenThing, TLBSWidget* Parent, TLBSWidgetList* Childs, Border Border)
		: TEWControlWidgetEvent(VTable, EvenThing, Parent, Childs, Border)
	{
		image = new IconProperties();
		keepTransparency = true;
	}

	TNTIconWidget(TLBSWidget* Parent, Border Border, int16_t Vnum, int16_t Unknown17)
		: TEWControlWidgetEvent(ClassSearcher::GetClassInfoFromName("TNTIconWidget").GetVTable()
		, 0x1, Parent, nullptr, Border)
		, unknown17(Unknown17)
	{
		image = new IconProperties(Vnum);
		keepTransparency = true;
	}

	void setSlot(int16_t Slot) noexcept { slot = Slot; }
	void setIconProperties(IconProperties* IconProperties) noexcept { image = IconProperties; }
	void setImageIf(int8_t Value) noexcept { imageIf = Value; }
	void setResized(bool Value) noexcept { resized = Value; }

	IconProperties* getIconProperties() noexcept { return image; }

protected:
	bool showEdgesInblue;	// 0x78
	char unknown14[15];		// 0x79
	int16_t clickX;			// 0x88
	int16_t clickY;			// 0x8A
	bool keepTransparency;	// 0x8C
	bool resized;			// 0x8D Weird behaviour, what is it really ?
	char unknown16[26];		// 0x8E
	/*
	0xA0 : callback doubleleft  click
	*/
	int8_t imageIf;			// 0xA8 5 for my turtle, other value = transparent. 1 on my sheep change to something animated.
	bool showEdgesInOrange;	// 0xA9
	char unknown17;			// 0xAA
	bool animate;			// 0xAB
	char unknown18[4];		// 0xAC
	IconProperties* image;	// 0xB0
	char unknown19[4];		// 0xB4
	int16_t slot;			// 0xB8
	char unknown20[26];		// 0xBA
};
static_assert(sizeof(TNTIconWidget) == 0xD4, "TNTIconWidget does not have a size of 0xD4.");

#pragma pack(pop)
