#pragma once
#include "../Properties/Graphical/WeaponGlowingStyle.h"
#include "../Enums/RarityType.h"
#pragma pack(push, 1)

class TMapPlayerObj // inherit btw
{
public:
	void setWeaponGlow(WeaponGlow WeaponGlow) { weaponGlow = WeaponGlow; }
	void setWeaponRarity(RarityType WeaponRarity) { weaponRarity = WeaponRarity; }
	void setWeaponUpgrade(Upgrade WeaponUpgrade) { weaponUpgrade = WeaponUpgrade; }

private:
	char uselessForNow[0x1D0];
	WeaponGlow weaponGlow; // 0x1D0 (FUN_0053c488 uses [eax+0x1d0]..[eax+0x1e1])
	char uselessForNow2[0x35]; // 0x1E2
	RarityType weaponRarity; // 0x217
	Upgrade weaponUpgrade; // 0x218
	char unknown[0x17];
};
static_assert(sizeof(TMapPlayerObj) == 0x230, "TMapPlayerObj does not have a size of 0x230.");

#pragma pack(pop)
