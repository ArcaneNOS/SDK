#pragma once
#include "TNTTimeAniIcon.h"
#pragma pack(push, 1)

class TPetSelectIcon : public TNTTimeAniIcon
{
public:
	[[nodiscard]] explicit TPetSelectIcon(TLBSWidget* Parent, Border Border)
		: TNTTimeAniIcon(ClassSearcher::GetClassInfoFromName("TPetSelectIcon").GetVTable(), 0x1, Parent, nullptr, Border)
	{}

protected:
	char unknown21[0x8]; // 0x124
};
static_assert(sizeof(TPetSelectIcon) == 0x12C, "TPetSelectIcon does not have a size of 0x12C");

#pragma pack(pop)
