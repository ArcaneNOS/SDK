#pragma once
#include "TNTNonMemIntHeadList.h"
#include "../../Resolver/AddressBook.h"
#include "../Properties/Graphical/IconProperties.h"
#pragma pack(push, 1)

class TNTCItemDataList : public TNTNonMemIntHeadList<ItemDataProperties>
{
public:
	TNTCItemDataList() : TNTNonMemIntHeadList<ItemDataProperties>() {}
	TNTCItemDataList(uint32_t Capacity) : TNTNonMemIntHeadList<ItemDataProperties>(Capacity) {}

	[[nodiscard]] static TNTCItemDataList* getNtInstance() noexcept
	{
		return AddressBook::Get().Get<TNTCItemDataList*>(AddressId::Singleton_TNTCItemDataList);
	}

private:
	char unknownPadding[0x10];
};
static_assert(sizeof(TNTCItemDataList) == 0x20, "TNTCItemDataList does not have a size of 0x20.");

#pragma pack(pop)
