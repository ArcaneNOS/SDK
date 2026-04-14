#pragma once
#include <cstdint>

enum class AddressId : uint32_t {
	// Singletons (5)
	Singleton_TSceneManager,
	Singleton_TPlayerObjManager,
	Singleton_TLBSWidgetHandler,
	Singleton_TNTConsignmentWidget,
	Singleton_TNTCItemDataList,

	// Widgets (6)
	Widget_TNTGameOptionWidget,
	Widget_TNTMonsterSummaryInfoWidget,
	Widget_TNTNewCharacterSkillInfoWidget,
	Widget_TNTNewCharacterStandardInfoWidget,
	Widget_TNTQuickSlotWidget,
	Widget_TMissionInfoWidget,

	// Packet hooks (3)
	Hook_PacketSend,
	Hook_PacketRecv,
	Hook_PacketThis,

	// Weapon hooks (2)
	Hook_WeaponUpgradeRarityDisplay,
	Hook_WeaponJmpback,

	// Armor hooks (2)
	Hook_ArmorNopStart,
	Hook_ArmorNopEnd,

	// Wing hooks (3)
	Hook_WingPreResolve,
	Hook_WingDisplay,
	Hook_WingJmpback,

	// Aura hooks (2)
	Hook_AuraDisplay,
	Hook_AuraJmpback,

	// Rarity text hooks (7)
	Hook_RarityTextStyle,
	Hook_RarityResetTextStyle,
	Hook_RarityTextDisplayHover,
	Hook_RarityTextDisplayHoverIf,
	Hook_RarityTextSheetArmor,
	Hook_RarityTextSheetMainWeapon,
	Hook_RarityTextSheetSecondaryWeapon,

	// Character role/nameplate hooks (1)
	Hook_PlayerNameColorDrawSetup,

	// Other hooks (6)
	Hook_NScliDataNOS,
	Hook_KeyBind,
	Hook_MotionDispatchCallsite,
	Hook_MotionSkillEvent,
	Hook_ArkWdgOverlayShowCallsite,
	Hook_ArkWdgOverlayHideCallsite,

	// Data pointers (4)
	Data_ColorFog,
	Data_ColorObject,
	Data_ServChan,
	Data_FpsSleepTimer,

	// Resolution (4)
	Res_WindowBase,
	Res_FuncAddy,
	Res_CheckAddress,
	Res_HookAddy,

	// Constructor layout patches (3) - resolved via findPatternByImmediate, not AddressBook
	Patch_CharInfoBaseOffset,
	Patch_CharInfoCenterWidth,
	Patch_CharInfoRightPanelX,

	// Winsock wrapper hooks (2)
	Hook_WinsockSend,
	Hook_WinsockRecv,

	// Function pointers (5)
	Func_ScrollBarNext,
	Func_ScrollBarPrevious,
	Func_MissionWidgetHandlePacket,
	Func_MissionTextWidgetSetText,
	Func_MissionWidgetSetDescription,
	Func_MissionWidgetRefreshDescription,

	_COUNT
};
