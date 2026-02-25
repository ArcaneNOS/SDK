#pragma once
#include "TEWCustomFormWidget.h"
#pragma pack(push, 1)

class TNTCustomMessageCoreWidget : public TEWCustomFormWidget
{
public:
	static constexpr std::string_view NAME = "TNTCustomMessageCoreWidget";

private:
	char unknown20[4];		// 0xC4
	wchar_t* textDisplayed;	// 0xC8
	char unknown21[4];		// 0xCC
	char unknown22[0xC];	// 0xD0

};
static_assert(sizeof(TNTCustomMessageCoreWidget) == 0xDC, "TNTCustomMessageCoreWidget does not have a size of 0xDC");
#pragma pack(pop)
