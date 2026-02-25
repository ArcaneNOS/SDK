#pragma once
#include "TGameRootWidget.h"
#include "../../Resolver/AddressBook.h"
#pragma pack(push, 1)

class TLBSWidgetHandler : public TObject
{
public:
	static constexpr std::string_view NAME = "TLBSWidgetHandler";

	TGameRootWidget* getGameRootWidget()
	{
		if (gameRootWidget == nullptr)
		{
			auto _ = Logger::PushPopModuleName(NAME.data());
			Logger::Error("gameRootWidget == nullptr");
		}
		return gameRootWidget;
	}

	static TLBSWidgetHandler* getNtInstance()
	{
		return AddressBook::Get().Get<TLBSWidgetHandler*>(AddressId::Singleton_TLBSWidgetHandler);
	}

private:
	int32_t TNosTaleMainF; // 0x0004 TODO: class named TNosTaleMainF
	uint16_t aspectRatioX; // 0x0008
	uint16_t aspectRatioY; // 0x000A
	TGameRootWidget* gameRootWidget; // 0x000C
	char padding[0x468];
};
static_assert(sizeof(TLBSWidgetHandler) == 0x478, "TLBSWidgetHandler does not have a size of 0x478.");

#pragma pack(pop)
