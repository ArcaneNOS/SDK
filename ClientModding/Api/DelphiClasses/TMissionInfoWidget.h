#pragma once
#include "TEWControlWidgetEX.h"
#include "TEWCustomPanelWidget.h"
#include "TEWGraphicButtonWidget.h"
#include "TEWLabel.h"
#include "TEWCustomFormWidget.h"
#include "TEWScrollBar.h"
#include "TNTIconWidget.h"
#include <cstddef>
#include <string_view>
#pragma pack(push, 1)

class TMissionInfoWidget : public TEWCustomFormWidget
{
public:
	static constexpr std::string_view NAME = "TMissionInfoWidget";

	char pad_00C4[0x04];                       // 0x00C4
	TEWCustomPanelWidget* rewardPanelTop;     // 0x00C8
	TEWCustomPanelWidget* rewardPanelMiddle;  // 0x00CC
	TEWCustomPanelWidget* actionPanelBottom;  // 0x00D0
	void* summaryTextWidget;                  // 0x00D4 ctor 0x004A1A4C
	void* headerTextWidget;                   // 0x00D8 ctor 0x004A1A4C
	TEWLabel* progressRangeLabel;             // 0x00DC
	TEWLabel* progressAmountLabel;            // 0x00E0
	TEWLabel* missionTypeLabel;               // 0x00E4
	TEWControlWidgetEX* missionTypeIcon;      // 0x00E8
	TNTIconWidget* rewardIconsTop[5];         // 0x00EC
	TNTIconWidget* rewardIconsMiddleLeft[2];  // 0x0100
	TNTIconWidget* rewardIconsMiddleRight[3]; // 0x0108
	void* rewardDataTop;                      // 0x0114
	void* rewardDataMiddleLeft;               // 0x0118
	void* rewardDataMiddleRight;              // 0x011C
	TNTIconWidget* summaryIcon;               // 0x0120
	TEWGraphicButtonWidget* primaryActionButton; // 0x0124
	int32_t packetTripletValue0;              // 0x0128
	uint8_t packetTripletValue1;              // 0x012C
	uint8_t packetTripletValue2;              // 0x012D
	uint8_t packetValue1;                     // 0x012E
	uint8_t packetValue2;                     // 0x012F
	char pad_0130[0x08];                      // 0x0130
	int32_t numericToken0;                    // 0x0138
	int32_t numericToken1;                    // 0x013C
	int32_t numericToken2;                    // 0x0140
	uint8_t buttonRouteFlag;                  // 0x0144
	uint8_t buttonRouteResolved;              // 0x0145
	uint8_t actionButtonVisible;              // 0x0146
	int32_t actionRouteValue;                 // 0x0147
	char pad_014B[0x01];                      // 0x014B
	int32_t centeredFooterOffset;             // 0x014C
	int32_t topPanelOriginalY;                // 0x0150
	int32_t middlePanelOriginalY;             // 0x0154
	int32_t bottomPanelOriginalY;             // 0x0158
	int32_t animationTick;                    // 0x015C
	int32_t topPanelTargetOffset;             // 0x0160
	int32_t middlePanelTargetOffset;          // 0x0164
	int32_t bottomPanelTargetOffset;          // 0x0168
	int32_t lastRefreshTick;                  // 0x016C
	TEWScrollBar* descriptionScrollWidget;    // 0x0170 ctor 0x004AD6C8
	void* descriptionTextWidget;              // 0x0174 ctor 0x004A3134
	int32_t deferredCallbackTicks;            // 0x0178
};

static_assert(offsetof(TMissionInfoWidget, rewardPanelTop) == 0x00C8, "rewardPanelTop offset mismatch");
static_assert(offsetof(TMissionInfoWidget, headerTextWidget) == 0x00D8, "headerTextWidget offset mismatch");
static_assert(offsetof(TMissionInfoWidget, missionTypeLabel) == 0x00E4, "missionTypeLabel offset mismatch");
static_assert(offsetof(TMissionInfoWidget, rewardIconsTop) == 0x00EC, "rewardIconsTop offset mismatch");
static_assert(offsetof(TMissionInfoWidget, summaryIcon) == 0x0120, "summaryIcon offset mismatch");
static_assert(offsetof(TMissionInfoWidget, primaryActionButton) == 0x0124, "primaryActionButton offset mismatch");
static_assert(offsetof(TMissionInfoWidget, packetTripletValue0) == 0x0128, "packetTripletValue0 offset mismatch");
static_assert(offsetof(TMissionInfoWidget, numericToken0) == 0x0138, "numericToken0 offset mismatch");
static_assert(offsetof(TMissionInfoWidget, descriptionScrollWidget) == 0x0170, "descriptionScrollWidget offset mismatch");
static_assert(offsetof(TMissionInfoWidget, descriptionTextWidget) == 0x0174, "descriptionTextWidget offset mismatch");
static_assert(sizeof(TMissionInfoWidget) == 0x017C, "TMissionInfoWidget does not have a size of 0x017C.");

#pragma pack(pop)
