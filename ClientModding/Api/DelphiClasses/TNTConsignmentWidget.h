#pragma once
#include "TEWCustomFormWidget.h"
#include "TEWControlWidgetMouseEvent.h"
#include "../../Resolver/AddressBook.h"
#pragma pack(push, 1)

class TNTConsignmentWidget : public TEWCustomFormWidget
{
public:
	static constexpr std::string_view NAME = "TNTConsignmentWidget";

	[[nodiscard]] static TNTConsignmentWidget* getNtInstance()
	{
		return AddressBook::Get().Get<TNTConsignmentWidget*>(AddressId::Singleton_TNTConsignmentWidget);
	}

	TEWControlWidgetMouseEvent* getBodyWidget() { return content; }

protected:
	char unknown20[4]; // 0x00BC
	TEWControlWidgetMouseEvent* content; // 0x00C0
	char unknown21[0x6B8]; // 0x00C4
};
static_assert(sizeof(TNTConsignmentWidget) == 0x077C, "TNTConsignmentWidget does not have a size of 0x077C.");

#pragma pack(pop)
