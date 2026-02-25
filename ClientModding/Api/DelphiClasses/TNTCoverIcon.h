#pragma once
#include "TNTIconWidget.h"
#include "../Properties/Graphical/IconProperties.h"
#pragma pack(push, 1)

class TNTCoverIcon : public TNTIconWidget
{
public:
	TNTCoverIcon(TLBSWidget* Parent, Border Border, Bgra Filter)
		: TNTIconWidget(ClassSearcher::GetClassInfoFromName("TNTCoverIcon").GetVTable()
		, 0x1, Parent, nullptr, Border)
		, filter(Filter)
	{

	}

	void setFilter(Bgra Filter) { filter = Filter; }
	void setUseFilter(bool UseFilter) { useFilter = UseFilter; }

	Bgra getFilter() const { return filter; }
	bool isUsingFilter() const { return useFilter; } bool getUseFilter() const { return isUsingFilter(); }

protected:
	char unknown21[4];	// 0xD4
	Bgra filter;		// 0xD8
	bool useFilter;		// 0xDC
	char unknown22[3];	// 0xDD
};
static_assert(sizeof(TNTCoverIcon) == 0xE0, "TNTCoverIcon does not have a size of 0xE0.");

#pragma pack(pop)
