#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "NewCharacterStandardInfoWidget.h"
#include "../../../../Resolver/AddressBook.h"
#include "../../../../Resolver/PatternRegistry.h"
#include "../../../../MemoryHelper/PatternScan.h"
#include "../../../../MemoryHelper/Patch.h"
#include "../../../../Utils/Logger.h"
#include <cstddef>
#include <cstdint>
#include <cwctype>
#include <cwchar>

namespace
{
    constexpr int kDefaultWidth = 0x251; // 593 from FUN_0064e264 root border.
    constexpr int kLeftSectionGrowX = 40;
    constexpr int kMainShiftX = 80 + kLeftSectionGrowX; // keep the original wider-window gain and add room for the left stats block.
    constexpr int kCenterPanelShiftX = kLeftSectionGrowX;
    constexpr int kCenterPanelGrowX = 116; // preserve the existing wider middle column.
    constexpr int kRightSectionShiftX = kCenterPanelShiftX + kCenterPanelGrowX; // keep right panel aligned after left + middle expansion.
    constexpr int kCharacterTabIndex = 0;

    constexpr uintptr_t kCurrentTabOffset = 0x2D4; // validated in FUN_0065a554.
    constexpr uintptr_t kCloseButtonOffset = 0xC8;
    constexpr uintptr_t kQuestionButtonOffset = 0xCC;
    constexpr uintptr_t kColoredLabelsOffset = 0xE8;
    constexpr uintptr_t kPlayerInfoLabelsOffset = 0xEC;
    constexpr uintptr_t kLeftSectionHeaderWidgetsOffset = 0xD4; // 5 header strips: Name/Level/Reputation/Health/Mana.
    constexpr uintptr_t kLeftStatsPanelOffset = 0x180; // bottom gray panel containing KD/Popularity/Monthly CP/CP left.
    constexpr uintptr_t kEquipmentWidgetsOffset = 0xF0; // 18 controls + 18 icons.
    constexpr uintptr_t kLeftPanelOffset = 0xA214;
    constexpr uintptr_t kCenterPanelOffset = 0xA218;
    constexpr uintptr_t kRightPanelOffset = 0xA21C;
    constexpr uintptr_t kSpGlowEffect1Offset = 0xA224;
    constexpr uintptr_t kSpGlowEffect2Offset = 0xA228;
    constexpr uintptr_t kPlayerStatIconsBaseOffset = 0x248; // FUN_00659f40: 15 middle icons, skips 2 and 5.
    constexpr uintptr_t kPartnerInfoLabelsOffset = 0x334; // Ghidra: FUN_0064e264 @ 0x006516D2.
    constexpr uintptr_t kPartnerEquipmentIconsBaseOffset = 0x338; // 2 companion equipment icons.
    constexpr uintptr_t kPartnerTopWidgetsBaseOffset = 0x340; // 6 small companion right-section widgets.
    constexpr uintptr_t kPartnerEquipmentPanelsBaseOffset = 0x358; // 2 companion equipment slot panels.
    constexpr uintptr_t kPartnerLowerRightIconsBaseOffset = 0x390; // 36 lower-right companion icons.
    constexpr uintptr_t kPartnerRightPanelsBaseOffset = 0x420; // 10 right-side companion panels.
    constexpr uintptr_t kPartnerSpecialistIconsBaseOffset = 0x448; // 12 specialist icons, one per partner.
    constexpr uintptr_t kPartnerRightValueLabelsBaseOffset = 0x488; // 2 right-side companion labels.
    constexpr uintptr_t kPartnerRightColumnIconsBaseOffset = 0x544; // 24 companion icons for the right-most top/mid slot column.
    constexpr uintptr_t kPartnerDropdownButtonsBaseOffset = 0x49C; // 4 left-side dropdown state buttons.
    constexpr uintptr_t kPartnerDropdownArrowOffset = 0x4AC; // left-side dropdown arrow button.
    constexpr uintptr_t kPartnerRightButtonsBaseOffset = 0x4B4; // 36 right-side companion widgets.
    constexpr uintptr_t kPartnerLowerRightButtonsBaseOffset = 0x5A4; // 36 lower-right companion widgets.
    constexpr uintptr_t kPartnerUpperRightIconsBaseOffset = 0x634; // 24 upper-right companion icons.
    constexpr uintptr_t kPartnerSkillIconsBaseOffset = 0x694; // 24 right-side companion icons.
    constexpr uintptr_t kPartnerStatIconsBaseOffset = 0x6F4; // 12 companion stat/resistance icons.
    constexpr uintptr_t kPetInfoLabelsOffset = 0x72C; // Ghidra: FUN_0064e264 @ 0x00653111.
    constexpr uintptr_t kPetStatIconsBaseOffset = 0x734; // second 12-icon companion stat/resistance strip.
    constexpr int kResistanceIconStartIndex = 11; // last 4 entries in the 15-item icon array.
    constexpr int kMiddlePanelIconCountBeforeResistance = 11; // first 11 slots are the vertical icon strip shown on the left of the center panel.
    constexpr int kLeftSectionHeaderWidgetCount = 5;
    constexpr int kMateMiddlePanelIconCountBeforeResistance = 8; // companion strip: 8 stat rows, then 4 resistance icons.
    constexpr int kMateResistanceIconStartIndex = 8;
    constexpr int kPartnerEquipmentIconCount = 2;
    constexpr int kPartnerTopWidgetCount = 6;
    constexpr int kPartnerEquipmentPanelCount = 2;
    constexpr int kPartnerLowerRightIconCount = 36;
    constexpr int kPartnerRightPanelCount = 10;
    constexpr int kPartnerSpecialistIconCount = 12;
    constexpr int kPartnerRightValueLabelCount = 2;
    constexpr int kPartnerDropdownButtonCount = 4;
    constexpr int kPartnerRightColumnIconCount = 24;
    constexpr int kPartnerRightButtonCount = 36;
    constexpr int kPartnerLowerRightButtonCount = 36;
    constexpr int kPartnerUpperRightIconCount = 24;
    constexpr int kPartnerSkillIconCount = 24;

    constexpr int kEquipmentWidgetCount = 18 * 2;
    constexpr std::uint16_t kMiddleTextMinX = 0x100;
    constexpr std::uint16_t kMiddleTextMaxX = 0x190;
    constexpr std::uint16_t kOrigLeftPanelX = 0x67;
    constexpr std::uint16_t kOrigLeftPanelWidth = 0x85;
    constexpr std::uint16_t kOrigInfoLabelsWidth = 0x233;
    constexpr std::uint16_t kOrigCenterPanelX = 0xED;
    constexpr std::uint16_t kOrigRightPanelX = 0x17D;
    constexpr std::uint16_t kOrigMiddleIconX = 0xF3;
    constexpr std::uint16_t kOrigMateResistanceRightX = 0x135;
    constexpr std::uint16_t kOrigPartnerTitleX = 0x187;
    constexpr std::uint16_t kOrigPartnerFooterX = 0x168;
    constexpr std::uint16_t kOrigPartnerTitleY = 0x32;
    constexpr std::uint16_t kOrigPartnerSpecialistTitleY = 0xAF;
    constexpr std::uint16_t kOrigPartnerAgilityY = 0x143;
    constexpr std::uint16_t kOrigPartnerTitlePx = 0x96;
    constexpr std::uint16_t kOrigPartnerWideRightPx = 0xC8;
    constexpr std::int16_t kPartnerRightTextPaddingX = 4;
    constexpr std::int16_t kMiddleIconInsetX = kOrigMiddleIconX - kOrigCenterPanelX; // keep the icon strip 6px from the center panel border.

    // Uniform shift for center-column text X positions: panel shift + half the panel expansion.
    constexpr std::int16_t kTextPositionShiftX = kCenterPanelShiftX + (kCenterPanelGrowX / 2); // 98

    // Original center-column text X coordinates (from constructor FUN_0064e264).
    constexpr std::uint16_t kOrigStatX = 0x10D; // 269 - most stat values
    constexpr std::uint16_t kOrigIndentedX = 0x102; // 258 - indented stat rows
    constexpr std::uint16_t kOrigBottomLeftX = 0x10A; // 266 - bottom-left pair
    constexpr std::uint16_t kOrigBottomRightX = 0x14C; // 332 - bottom-right pair

    constexpr std::uint16_t kOrigLeftTextX = 0x6D;
    constexpr std::uint16_t kOrigLeftTextAltX = 0x6E;
    constexpr std::uint16_t kOrigLeftValueX = 0xBE;
    constexpr std::uint16_t kOrigLeftHeaderTextPx = 0x7D;
    constexpr std::uint16_t kOrigLeftWidePx = 0x79;
    constexpr std::uint16_t kOrigLeftWideAltPx = 0x7A;
    constexpr std::uint16_t kOrigLeftShortPx = 0x41;
    constexpr std::uint16_t kOrigLeftValuePx = 0x28;
    constexpr std::int16_t kLeftSectionStripInsetX = 2; // original strip starts 2px inside the left panel.
    constexpr std::int16_t kLeftStatsPanelLeftInsetX = 3; // keep the bottom box slightly inset so its border does not touch the left panel frame.
    constexpr std::int16_t kLeftStatsPanelRightInsetX = 3; // mirror the left inset so the smaller box stays centered inside the left panel.
    constexpr std::int16_t kLeftStatsPanelBottomInsetY = 1; // keep a small bottom margin inside the left panel.
    constexpr std::int16_t kLeftTextInsetX = 4; // keep text centered with a small padding inside the widened strip.
    constexpr std::uint32_t kOrigStatsPanelX = 0x6C;
    constexpr std::uint32_t kOrigStatsPanelY = 0x112;
    constexpr std::uint32_t kOrigStatsPanelWidth = 0x7C;
    constexpr std::uint32_t kOrigStatsPanelHeight = 0x44;
    constexpr std::uint32_t kOrigReputationIconX = 0xAE; // Ghidra: FUN_0064e264 @ 0x006507B9.
    constexpr std::uint32_t kOrigReputationIconY = 0xB4;
    constexpr std::uint32_t kOrigReputationIconWidth = 0x10;
    constexpr std::uint32_t kOrigReputationIconHeight = 0x10;
    constexpr std::uint16_t kOrigReputationLineY = 0xB5;
    constexpr std::uint16_t kOrigBottomStatsLineMinY = 0x113;
    constexpr std::int16_t kOrigReputationGroupWidth = kOrigLeftWidePx;
    constexpr std::int16_t kOrigReputationRightOffsetX = kOrigLeftValueX - kOrigLeftTextX;
    constexpr std::int16_t kOrigReputationIconGapToValueX = kOrigLeftValueX - kOrigReputationIconX;
    constexpr std::int16_t kReputationTextPaddingX = 2; // reserve a couple of pixels around each text so the icon does not visually touch it.
    constexpr std::int16_t kReputationIconSideGapX = 6; // keep clear spacing around the medal even when the reputation number is unusually long.

    template <typename T>
    inline T* readPtr(void* base, uintptr_t offset)
    {
        return *(T**)((uintptr_t)base + offset);
    }

    void alignPartnerInfoTextFallback(TNTNewCharacterStandardInfoWidget* widget, TEWLabels* labels);

    inline bool isWidgetType(TLBSWidget* widget, uint32_t expectedVTable)
    {
        return widget != nullptr && widget->getVTable() == expectedVTable;
    }

    int measureTextWidthPx(const wchar_t* text) noexcept
    {
        if (text == nullptr || *text == L'\0') return 0;

        const auto length = static_cast<int>(wcslen(text));
        HDC dc = GetDC(nullptr);
        if (dc == nullptr)
            return length * 6;

        HGDIOBJ font = GetStockObject(DEFAULT_GUI_FONT);
        HGDIOBJ previous = SelectObject(dc, font);
        SIZE size{};
        const BOOL ok = GetTextExtentPoint32W(dc, text, length, &size);
        if (previous != nullptr)
            SelectObject(dc, previous);
        ReleaseDC(nullptr, dc);

        if (!ok)
            return length * 6;
        return size.cx;
    }

    bool isLikelyNumericText(const wchar_t* text) noexcept
    {
        if (text == nullptr || *text == L'\0') return false;

        bool hasDigit = false;
        for (const wchar_t* p = text; *p != L'\0'; ++p)
        {
            if (std::iswdigit(*p))
            {
                hasDigit = true;
                continue;
            }

            if (std::iswalpha(*p))
                return false;
        }

        return hasDigit;
    }

    std::uint8_t* findPatternByImmediate(
        const char* pattern,
        const char* mask,
        std::size_t immediateOffset,
        std::uint32_t oldValue,
        std::uint32_t newValue)
    {
        std::uint32_t start = 0;
        while (true)
        {
            auto* match = reinterpret_cast<std::uint8_t*>(PatternScan(pattern, mask, 0, start));
            if (match == nullptr) return nullptr;

            const auto current = *reinterpret_cast<std::uint32_t*>(match + immediateOffset);
            if (current == oldValue || current == newValue) return match;

            start = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(match) + 1);
        }
    }

    void centerMiddleTextFallback(TEWLabels* labels)
    {
        if (labels == nullptr) return;

        // If constructor patch already applied, values are already shifted.
        bool hasOriginalMiddleX = false;
        const auto lineCount = static_cast<int>(labels->getNLines());
        for (int i = 0; i < lineCount; i++)
        {
            auto* textPosition = labels->getTextPosition(i);
            if (textPosition == nullptr) continue;
            const auto x = static_cast<std::uint16_t>(textPosition->getX());
            if (x == kOrigStatX || x == kOrigIndentedX || x == kOrigBottomLeftX || x == kOrigBottomRightX)
            {
                hasOriginalMiddleX = true;
                break;
            }
        }

        if (!hasOriginalMiddleX) return;

        for (int i = 0; i < lineCount; i++)
        {
            auto* textPosition = labels->getTextPosition(i);
            if (textPosition == nullptr) continue;

            const auto x = static_cast<std::uint16_t>(textPosition->getX());
            if (x < kMiddleTextMinX || x > kMiddleTextMaxX) continue;
            textPosition->setX(static_cast<std::int16_t>(x + kTextPositionShiftX));
        }
    }

    void centerResistanceIcons(TNTNewCharacterStandardInfoWidget* widget)
    {
        if (widget == nullptr) return;

        for (int i = 0; i < 4; i++)
        {
            auto* icon = readPtr<TNTIconWidget>(
                widget,
                kPlayerStatIconsBaseOffset + static_cast<uintptr_t>((kResistanceIconStartIndex + i) * 4));
            if (icon != nullptr)
            {
                icon->moveWidget(kTextPositionShiftX, 0);
            }
        }
    }

    void centerMateResistanceIcons(TNTNewCharacterStandardInfoWidget* widget, uintptr_t iconBaseOffset)
    {
        if (widget == nullptr) return;

        for (int i = 0; i < 4; i++)
        {
            auto* icon = readPtr<TNTIconWidget>(
                widget,
                iconBaseOffset + static_cast<uintptr_t>((kMateResistanceIconStartIndex + i) * 4));
            if (icon == nullptr) continue;

            const auto currentX = static_cast<std::uint16_t>(icon->getBorder().topLeftX);
            if (currentX != kOrigMiddleIconX && currentX != kOrigMateResistanceRightX) continue;

            icon->moveWidget(kTextPositionShiftX, 0);
        }
    }

    void pinMiddleStatIconsToPanelLeft(TNTNewCharacterStandardInfoWidget* widget)
    {
        if (widget == nullptr) return;

        auto* centerPanel = readPtr<TEWCustomPanelWidget>(widget, kCenterPanelOffset);
        if (centerPanel == nullptr) return;

        const auto desiredIconX = static_cast<std::int16_t>(centerPanel->getBorder().topLeftX + kMiddleIconInsetX);
        for (int i = 0; i < kMiddlePanelIconCountBeforeResistance; i++)
        {
            if (i == 2 || i == 5) continue;

            auto* icon = readPtr<TNTIconWidget>(
                widget,
                kPlayerStatIconsBaseOffset + static_cast<uintptr_t>(i * 4));
            if (icon == nullptr) continue;

            const auto currentIconX = icon->getBorder().topLeftX;
            if (currentIconX == desiredIconX) continue;

            icon->moveWidget(static_cast<std::int16_t>(desiredIconX - currentIconX), 0);
        }
    }

    void pinMateStatIconsToPanelLeft(TNTNewCharacterStandardInfoWidget* widget, uintptr_t iconBaseOffset)
    {
        if (widget == nullptr) return;

        auto* centerPanel = readPtr<TEWCustomPanelWidget>(widget, kCenterPanelOffset);
        if (centerPanel == nullptr) return;

        const auto desiredIconX = static_cast<std::int16_t>(centerPanel->getBorder().topLeftX + kMiddleIconInsetX);
        for (int i = 0; i < kMateMiddlePanelIconCountBeforeResistance; i++)
        {
            if (i == 2) continue;

            auto* icon = readPtr<TNTIconWidget>(
                widget,
                iconBaseOffset + static_cast<uintptr_t>(i * 4));
            if (icon == nullptr) continue;

            const auto currentIconX = icon->getBorder().topLeftX;
            if (currentIconX == desiredIconX) continue;

            icon->moveWidget(static_cast<std::int16_t>(desiredIconX - currentIconX), 0);
        }
    }

    void resizeLeftSectionWidgets(TNTNewCharacterStandardInfoWidget* widget)
    {
        if (widget == nullptr) return;

        static const uint32_t panelVTable = ClassSearcher::GetClassInfoFromName("TEWCustomPanelWidget").GetVTable();

        auto* leftPanel = readPtr<TLBSWidget>(widget, kLeftPanelOffset);
        if (leftPanel == nullptr) return;

        auto leftPanelBorder = leftPanel->getBorder();
        const auto desiredStripX = static_cast<std::int16_t>(leftPanelBorder.topLeftX + kLeftSectionStripInsetX);
        const auto desiredStripWidth = static_cast<std::int16_t>(leftPanelBorder.getWidth() - (kLeftSectionStripInsetX * 2));

        auto** headerWidgets = reinterpret_cast<TLBSWidget**>((uintptr_t)widget + kLeftSectionHeaderWidgetsOffset);
        for (int i = 0; i < kLeftSectionHeaderWidgetCount; i++)
        {
            auto* header = headerWidgets[i];
            if (header == nullptr) continue;

            auto border = header->getBorder();
            if (border.topLeftX == desiredStripX && border.getWidth() == desiredStripWidth) continue;

            header->setWidgetBorder(Border(desiredStripX, border.topLeftY, desiredStripWidth, border.getHeight()));
        }

        auto* statsPanel = readPtr<TEWCustomPanelWidget>(widget, kLeftStatsPanelOffset);
        if (statsPanel != nullptr)
        {
            auto border = statsPanel->getBorder();
            const auto desiredStatsPanelX = static_cast<std::int16_t>(leftPanelBorder.topLeftX + kLeftStatsPanelLeftInsetX);
            const auto desiredStatsPanelWidth = static_cast<std::int16_t>(
                leftPanelBorder.getWidth() - kLeftStatsPanelLeftInsetX - kLeftStatsPanelRightInsetX);
            const auto desiredStatsPanelHeight = static_cast<std::int16_t>(
                leftPanelBorder.botRightY - border.topLeftY - kLeftStatsPanelBottomInsetY);

            if (isWidgetType(statsPanel, panelVTable))
            {
                const auto deltaX = static_cast<std::int16_t>(desiredStatsPanelX - border.topLeftX);
                const auto deltaWidth = static_cast<std::int16_t>(desiredStatsPanelWidth - border.getWidth());
                const auto deltaHeight = static_cast<std::int16_t>(desiredStatsPanelHeight - border.getHeight());

                if (deltaX != 0)
                {
                    statsPanel->moveWidget(deltaX, 0);
                }

                if (deltaWidth != 0 || deltaHeight != 0)
                {
                    statsPanel->incrementSize(deltaWidth, deltaHeight);
                }
            }
            else if (border.topLeftX != desiredStatsPanelX ||
                     border.getWidth() != desiredStatsPanelWidth ||
                     border.getHeight() != desiredStatsPanelHeight)
            {
                statsPanel->setWidgetBorder(
                    Border(desiredStatsPanelX, border.topLeftY, desiredStatsPanelWidth, desiredStatsPanelHeight));
            }
        }
    }

    bool centerReputationValueGroup(TNTNewCharacterStandardInfoWidget* widget, TEWLabels* firstLabels, TEWLabels* secondLabels)
    {
        if (widget == nullptr || widget->reputationIconWidget == nullptr) return false;

        auto* leftPanel = readPtr<TLBSWidget>(widget, kLeftPanelOffset);
        if (leftPanel == nullptr) return false;

        TextPosition* candidates[4]{};
        int candidateCount = 0;

        const auto appendNumericCandidates = [&](TEWLabels* labels)
        {
            if (labels == nullptr) return;

            const auto lineCount = static_cast<int>(labels->getNLines());
            for (int i = 0; i < lineCount; i++)
            {
                auto* textPosition = labels->getTextPosition(i);
                if (textPosition == nullptr) continue;
                if (static_cast<std::uint16_t>(textPosition->getY()) != kOrigReputationLineY) continue;
                if (!isLikelyNumericText(textPosition->getText())) continue;
                if (candidateCount >= 4) break;

                candidates[candidateCount++] = textPosition;
            }
        };

        appendNumericCandidates(firstLabels);
        appendNumericCandidates(secondLabels);

        TextPosition* leftValueText = nullptr;
        TextPosition* rightValueText = nullptr;
        for (int i = 0; i < candidateCount; i++)
        {
            auto* textPosition = candidates[i];
            if (textPosition == nullptr) continue;

            if (leftValueText == nullptr || textPosition->getX() < leftValueText->getX())
                leftValueText = textPosition;
            if (rightValueText == nullptr || textPosition->getX() > rightValueText->getX())
                rightValueText = textPosition;
        }

        if (leftValueText == nullptr || rightValueText == nullptr || leftValueText == rightValueText)
            return false;

        const auto measuredLeftWidth = measureTextWidthPx(leftValueText->getText());
        const auto measuredRightWidth = measureTextWidthPx(rightValueText->getText());
        const auto leftTextWidth = static_cast<std::int16_t>(
            (measuredLeftWidth > kOrigLeftShortPx ? measuredLeftWidth : kOrigLeftShortPx) + (kReputationTextPaddingX * 2));
        const auto rightTextWidth = static_cast<std::int16_t>(
            (measuredRightWidth > kOrigLeftValuePx ? measuredRightWidth : kOrigLeftValuePx) + (kReputationTextPaddingX * 2));

        auto leftPanelBorder = leftPanel->getBorder();
        auto iconBorder = widget->reputationIconWidget->getBorder();
        const auto totalGroupWidth = static_cast<std::int16_t>(
            leftTextWidth + kReputationIconSideGapX + iconBorder.getWidth() + kReputationIconSideGapX + rightTextWidth);
        const auto desiredGroupX = static_cast<std::int16_t>(
            leftPanelBorder.topLeftX + ((leftPanelBorder.getWidth() - totalGroupWidth) / 2));
        const auto desiredIconX = static_cast<std::int16_t>(desiredGroupX + leftTextWidth + kReputationIconSideGapX);
        const auto desiredRightValueX = static_cast<std::int16_t>(
            desiredIconX + iconBorder.getWidth() + kReputationIconSideGapX);

        leftValueText->setX(desiredGroupX);
        leftValueText->setPxPerLine(leftTextWidth);
        rightValueText->setX(desiredRightValueX);
        rightValueText->setPxPerLine(rightTextWidth);

        if (iconBorder.topLeftX != desiredIconX)
        {
            widget->reputationIconWidget->moveWidget(
                static_cast<std::int16_t>(desiredIconX - iconBorder.topLeftX),
                0);
        }

        return true;
    }

    void recenterMateLeftTextFallback(TNTNewCharacterStandardInfoWidget* widget, TEWLabels* labels)
    {
        if (widget == nullptr || labels == nullptr) return;

        auto* leftPanel = readPtr<TLBSWidget>(widget, kLeftPanelOffset);
        if (leftPanel == nullptr) return;

        auto leftPanelBorder = leftPanel->getBorder();
        const auto desiredLeftTextX = static_cast<std::int16_t>(leftPanelBorder.topLeftX + kLeftTextInsetX);
        const auto desiredLeftTextPx = static_cast<std::int16_t>(leftPanelBorder.getWidth() - (kLeftTextInsetX * 2));

        const auto lineCount = static_cast<int>(labels->getNLines());
        for (int i = 0; i < lineCount; i++)
        {
            auto* textPosition = labels->getTextPosition(i);
            if (textPosition == nullptr) continue;
            if (static_cast<std::uint16_t>(textPosition->getX()) >= kMiddleTextMinX) continue;

            textPosition->setX(desiredLeftTextX);
            textPosition->setPxPerLine(desiredLeftTextPx);
        }
    }

    void recenterLeftTextFallback(TNTNewCharacterStandardInfoWidget* widget, TEWLabels* labels)
    {
        if (widget == nullptr || labels == nullptr) return;

        auto* leftPanel = readPtr<TLBSWidget>(widget, kLeftPanelOffset);
        if (leftPanel == nullptr) return;
        auto* statsPanel = readPtr<TLBSWidget>(widget, kLeftStatsPanelOffset);

        auto leftPanelBorder = leftPanel->getBorder();
        const auto desiredLeftTextX = static_cast<std::int16_t>(leftPanelBorder.topLeftX + kLeftTextInsetX);
        const auto desiredLeftTextPx = static_cast<std::int16_t>(leftPanelBorder.getWidth() - (kLeftTextInsetX * 2));
        const auto desiredReputationGroupX = static_cast<std::int16_t>(
            leftPanelBorder.topLeftX + ((leftPanelBorder.getWidth() - kOrigReputationGroupWidth) / 2));
        const auto desiredReputationValueX = static_cast<std::int16_t>(desiredReputationGroupX + kOrigReputationRightOffsetX);

        std::int16_t desiredBottomTextX = desiredLeftTextX;
        std::int16_t desiredBottomTextPx = desiredLeftTextPx;
        if (statsPanel != nullptr)
        {
            auto statsPanelBorder = statsPanel->getBorder();
            desiredBottomTextX = static_cast<std::int16_t>(statsPanelBorder.topLeftX + kLeftTextInsetX);
            desiredBottomTextPx = static_cast<std::int16_t>(statsPanelBorder.getWidth() - (kLeftTextInsetX * 2));
        }

        const auto lineCount = static_cast<int>(labels->getNLines());
        bool touchedAnyLine = false;
        for (int i = 0; i < lineCount; i++)
        {
            auto* textPosition = labels->getTextPosition(i);
            if (textPosition == nullptr) continue;

            const auto x = static_cast<std::uint16_t>(textPosition->getX());
            const auto y = static_cast<std::uint16_t>(textPosition->getY());
            const auto pxPerLine = static_cast<std::uint16_t>(textPosition->getPxPerLine());

            if ((x == kOrigLeftTextX || x == desiredReputationGroupX) &&
                y == kOrigReputationLineY &&
                (pxPerLine == kOrigLeftShortPx || pxPerLine == kOrigLeftWidePx))
            {
                textPosition->setX(desiredReputationGroupX);
                touchedAnyLine = true;
                continue;
            }

            if ((x == kOrigLeftValueX || x == desiredReputationValueX) &&
                y == kOrigReputationLineY &&
                pxPerLine == kOrigLeftValuePx)
            {
                textPosition->setX(desiredReputationValueX);
                touchedAnyLine = true;
                continue;
            }

            if (y >= kOrigBottomStatsLineMinY &&
                (x == kOrigLeftTextAltX || x == desiredBottomTextX) &&
                (pxPerLine == kOrigLeftWideAltPx || pxPerLine == desiredBottomTextPx))
            {
                textPosition->setX(desiredBottomTextX);
                textPosition->setPxPerLine(desiredBottomTextPx);
                touchedAnyLine = true;
                continue;
            }

            if ((x == kOrigLeftTextX || x == kOrigLeftTextAltX || x == desiredLeftTextX) &&
                (pxPerLine == kOrigLeftHeaderTextPx || pxPerLine == kOrigLeftWidePx ||
                 pxPerLine == desiredLeftTextPx))
            {
                textPosition->setX(desiredLeftTextX);
                textPosition->setPxPerLine(desiredLeftTextPx);
                touchedAnyLine = true;
            }
        }

        if (!touchedAnyLine) return;
    }

    void beautifyLeftAndCenterPanels(TNTNewCharacterStandardInfoWidget* widget)
    {
        if (widget == nullptr) return;

        static const uint32_t panelVTable = ClassSearcher::GetClassInfoFromName("TEWCustomPanelWidget").GetVTable();

        auto* leftPanel = readPtr<TEWCustomPanelWidget>(widget, kLeftPanelOffset);
        auto* centerPanel = readPtr<TEWCustomPanelWidget>(widget, kCenterPanelOffset);

        if (isWidgetType(leftPanel, panelVTable) && leftPanel->getWidth() < (kOrigLeftPanelWidth + kLeftSectionGrowX))
        {
            leftPanel->incrementSize(kLeftSectionGrowX, 0);
        }

        if (isWidgetType(centerPanel, panelVTable))
        {
            const auto border = centerPanel->getBorder();
            if (border.topLeftX < (kOrigCenterPanelX + kCenterPanelShiftX))
            {
                centerPanel->moveWidget(kCenterPanelShiftX, 0);
            }
        }

        resizeLeftSectionWidgets(widget);
    }

    void expandInfoLabelCanvases(TNTNewCharacterStandardInfoWidget* widget)
    {
        if (widget == nullptr) return;

        constexpr uintptr_t kLabelOffsets[] = {
            kColoredLabelsOffset,
            kPlayerInfoLabelsOffset,
            kPartnerInfoLabelsOffset,
            kPetInfoLabelsOffset,
        };

        for (uintptr_t offset : kLabelOffsets)
        {
            auto* labels = readPtr<TEWLabels>(widget, offset);
            if (labels == nullptr) continue;

            const auto currentWidth = labels->getWidth();
            const auto desiredWidth = static_cast<int>(kOrigInfoLabelsWidth + kMainShiftX);
            if (currentWidth < desiredWidth)
            {
                labels->incrementSize(static_cast<std::int16_t>(desiredWidth - currentWidth), 0);
            }
        }
    }

    void refreshDynamicCompanionTextLayout(TNTNewCharacterStandardInfoWidget* widget)
    {
        if (widget == nullptr) return;

        expandInfoLabelCanvases(widget);

        auto* partnerInfoLabels = readPtr<TEWLabels>(widget, kPartnerInfoLabelsOffset);
        alignPartnerInfoTextFallback(widget, partnerInfoLabels);
    }

    void moveWidgetArrayIfInOldRightSection(
        TNTNewCharacterStandardInfoWidget* widget,
        uintptr_t baseOffset,
        int count)
    {
        if (widget == nullptr) return;

        auto** widgets = reinterpret_cast<TLBSWidget**>((uintptr_t)widget + baseOffset);
        for (int i = 0; i < count; i++)
        {
            auto* current = widgets[i];
            if (current == nullptr) continue;

            const auto currentX = static_cast<std::uint16_t>(current->getBorder().topLeftX);
            if (currentX < kOrigRightPanelX || currentX >= (kOrigRightPanelX + kRightSectionShiftX)) continue;

            current->moveWidget(kRightSectionShiftX, 0);
        }
    }

    void centerPartnerDropdownFallback(TNTNewCharacterStandardInfoWidget* widget)
    {
        if (widget == nullptr) return;

        auto* container = readPtr<TLBSWidget>(widget, kLeftStatsPanelOffset);
        if (container == nullptr)
        {
            container = readPtr<TLBSWidget>(widget, kLeftPanelOffset);
        }
        if (container == nullptr) return;

        auto** dropdownButtons = reinterpret_cast<TEWButtonWidget**>((uintptr_t)widget + kPartnerDropdownButtonsBaseOffset);
        auto* anchorButton = dropdownButtons[0];
        auto* arrowButton = readPtr<TEWGraphicButtonWidget>(widget, kPartnerDropdownArrowOffset);
        if (anchorButton == nullptr) return;

        auto anchorBorder = anchorButton->getBorder();
        auto arrowBorder = arrowButton != nullptr ? arrowButton->getBorder() : Border{};
        const auto buttonWidth = static_cast<std::int16_t>(anchorBorder.botRightX - anchorBorder.topLeftX);
        const auto arrowWidth = arrowButton != nullptr
            ? static_cast<std::int16_t>(arrowBorder.botRightX - arrowBorder.topLeftX)
            : static_cast<std::int16_t>(0);
        const auto gapWidth = arrowButton != nullptr
            ? static_cast<std::int16_t>(arrowBorder.topLeftX - anchorBorder.botRightX)
            : static_cast<std::int16_t>(0);

        auto containerBorder = container->getBorder();
        const auto totalWidth = static_cast<std::int16_t>(buttonWidth + gapWidth + arrowWidth);
        const auto desiredButtonX = static_cast<std::int16_t>(
            containerBorder.topLeftX +
            (((containerBorder.botRightX - containerBorder.topLeftX) - totalWidth) / 2));
        const auto deltaX = static_cast<std::int16_t>(desiredButtonX - anchorBorder.topLeftX);

        if (deltaX != 0)
        {
            for (int i = 0; i < kPartnerDropdownButtonCount; i++)
            {
                auto* button = dropdownButtons[i];
                if (button != nullptr)
                {
                    button->moveWidget(deltaX, 0);
                }
            }
        }

        if (arrowButton != nullptr)
        {
            const auto desiredArrowX = static_cast<std::int16_t>(desiredButtonX + buttonWidth + gapWidth);
            const auto arrowDeltaX = static_cast<std::int16_t>(desiredArrowX - arrowBorder.topLeftX);
            if (arrowDeltaX != 0)
            {
                arrowButton->moveWidget(arrowDeltaX, 0);
            }
        }
    }

    TLBSWidget* readIndexedWidget(TNTNewCharacterStandardInfoWidget* widget, uintptr_t baseOffset, int index)
    {
        if (widget == nullptr) return nullptr;
        return readPtr<TLBSWidget>(widget, baseOffset + static_cast<uintptr_t>(index * 4));
    }

    bool getPanelGroupBounds(
        TNTNewCharacterStandardInfoWidget* widget,
        const int* panelIndices,
        int panelIndexCount,
        Border& bounds)
    {
        bool hasAnyPanel = false;
        for (int i = 0; i < panelIndexCount; i++)
        {
            auto* panel = readIndexedWidget(widget, kPartnerRightPanelsBaseOffset, panelIndices[i]);
            if (panel == nullptr) continue;

            const auto border = panel->getBorder();
            if (!hasAnyPanel)
            {
                bounds = border;
                hasAnyPanel = true;
                continue;
            }

            if (border.topLeftX < bounds.topLeftX) bounds.topLeftX = border.topLeftX;
            if (border.topLeftY < bounds.topLeftY) bounds.topLeftY = border.topLeftY;
            if (border.botRightX > bounds.botRightX) bounds.botRightX = border.botRightX;
            if (border.botRightY > bounds.botRightY) bounds.botRightY = border.botRightY;
        }

        return hasAnyPanel;
    }

    void centerTextPositionInBounds(TextPosition* textPosition, const Border& bounds)
    {
        if (textPosition == nullptr) return;

        const auto width = static_cast<std::int16_t>(bounds.botRightX - bounds.topLeftX);
        if (width <= 0) return;

        auto desiredPx = static_cast<std::int16_t>(
            measureTextWidthPx(textPosition->getText()) + (kPartnerRightTextPaddingX * 2));
        if (desiredPx <= 0)
        {
            desiredPx = textPosition->getPxPerLine();
        }

        const auto desiredX = static_cast<std::int16_t>(
            bounds.topLeftX + ((width - desiredPx) / 2));
        textPosition->setX(desiredX);
        textPosition->setPxPerLine(desiredPx);
    }

    void leftAlignTextPositionToBoundsStart(TextPosition* textPosition, const Border& bounds)
    {
        if (textPosition == nullptr) return;

        const auto width = static_cast<std::int16_t>(bounds.botRightX - bounds.topLeftX);
        if (width <= 0) return;

        auto desiredPx = static_cast<std::int16_t>(measureTextWidthPx(textPosition->getText()));
        if (desiredPx <= 0)
        {
            desiredPx = textPosition->getPxPerLine();
        }

        textPosition->setX(bounds.topLeftX);
        textPosition->setPxPerLine(desiredPx);
    }

    void alignPartnerInfoTextFallback(TNTNewCharacterStandardInfoWidget* widget, TEWLabels* labels)
    {
        if (widget == nullptr || labels == nullptr) return;

        static const int kTopSlotPanelIndices[] = { 0, 1, 8 };
        static const int kBottomSlotPanelIndices[] = { 4, 5, 6 };
        static const int kSpecialistPanelIndices[] = { 7 };

        Border topSlotBounds{};
        Border bottomSlotBounds{};
        Border specialistBounds{};
        const bool hasTopSlotBounds = getPanelGroupBounds(widget, kTopSlotPanelIndices, 3, topSlotBounds);
        const bool hasBottomSlotBounds = getPanelGroupBounds(widget, kBottomSlotPanelIndices, 3, bottomSlotBounds);
        const bool hasSpecialistBounds = getPanelGroupBounds(widget, kSpecialistPanelIndices, 1, specialistBounds);

        const auto lineCount = static_cast<int>(labels->getNLines());
        for (int i = 0; i < lineCount; i++)
        {
            auto* textPosition = labels->getTextPosition(i);
            if (textPosition == nullptr) continue;

            const auto x = static_cast<std::uint16_t>(textPosition->getX());
            const auto y = static_cast<std::uint16_t>(textPosition->getY());

            if (y == kOrigPartnerTitleY &&
                hasTopSlotBounds)
            {
                leftAlignTextPositionToBoundsStart(textPosition, topSlotBounds);
                continue;
            }

            if (y == kOrigPartnerSpecialistTitleY &&
                hasSpecialistBounds)
            {
                centerTextPositionInBounds(textPosition, specialistBounds);
                continue;
            }

            if (y == kOrigPartnerAgilityY &&
                hasBottomSlotBounds)
            {
                centerTextPositionInBounds(textPosition, bottomSlotBounds);
                continue;
            }

            if (x == kOrigStatX || x == kOrigIndentedX || x == kOrigBottomLeftX || x == kOrigBottomRightX)
            {
                textPosition->setX(static_cast<std::int16_t>(x + kTextPositionShiftX));
            }
        }
    }

    void alignVisiblePartnerIconsToPanels(
        TNTNewCharacterStandardInfoWidget* widget,
        uintptr_t iconBaseOffset,
        int iconCount,
        const int* panelIndices,
        int panelIndexCount,
        bool centerInsidePanel)
    {
        if (widget == nullptr || panelIndices == nullptr || panelIndexCount <= 0) return;

        Border panelBorders[3]{};
        bool panelUsed[3]{};
        const int boundedPanelCount = panelIndexCount > 3 ? 3 : panelIndexCount;

        for (int i = 0; i < boundedPanelCount; i++)
        {
            auto* panel = readIndexedWidget(widget, kPartnerRightPanelsBaseOffset, panelIndices[i]);
            if (panel != nullptr)
            {
                panelBorders[i] = panel->getBorder();
            }
        }

        auto** icons = reinterpret_cast<TNTIconWidget**>((uintptr_t)widget + iconBaseOffset);
        for (int i = 0; i < iconCount; i++)
        {
            auto* icon = icons[i];
            if (icon == nullptr || !icon->isVisible()) continue;

            const auto iconBorder = icon->getBorder();
            int bestPanelSlot = -1;
            long bestDistance = LONG_MAX;

            for (int panelSlot = 0; panelSlot < boundedPanelCount; panelSlot++)
            {
                if (panelUsed[panelSlot]) continue;

                const auto& panelBorder = panelBorders[panelSlot];
                if (panelBorder.botRightX <= panelBorder.topLeftX || panelBorder.botRightY <= panelBorder.topLeftY) continue;

                const auto deltaX = static_cast<long>(iconBorder.topLeftX) - static_cast<long>(panelBorder.topLeftX);
                const auto deltaY = static_cast<long>(iconBorder.topLeftY) - static_cast<long>(panelBorder.topLeftY);
                const auto distance = (deltaX * deltaX) + (deltaY * deltaY);
                if (distance < bestDistance)
                {
                    bestDistance = distance;
                    bestPanelSlot = panelSlot;
                }
            }

            if (bestPanelSlot < 0) continue;

            panelUsed[bestPanelSlot] = true;
            const auto& panelBorder = panelBorders[bestPanelSlot];
            const auto iconWidth = static_cast<std::int16_t>(iconBorder.botRightX - iconBorder.topLeftX);
            const auto iconHeight = static_cast<std::int16_t>(iconBorder.botRightY - iconBorder.topLeftY);
            const auto panelWidth = static_cast<std::int16_t>(panelBorder.botRightX - panelBorder.topLeftX);
            const auto panelHeight = static_cast<std::int16_t>(panelBorder.botRightY - panelBorder.topLeftY);

            std::int16_t desiredX = panelBorder.topLeftX;
            std::int16_t desiredY = panelBorder.topLeftY;
            if (centerInsidePanel)
            {
                desiredX = static_cast<std::int16_t>(panelBorder.topLeftX + ((panelWidth - iconWidth) / 2));
                desiredY = static_cast<std::int16_t>(panelBorder.topLeftY + ((panelHeight - iconHeight) / 2));
            }

            const auto moveX = static_cast<std::int16_t>(desiredX - iconBorder.topLeftX);
            const auto moveY = static_cast<std::int16_t>(desiredY - iconBorder.topLeftY);
            if (moveX != 0 || moveY != 0)
            {
                icon->moveWidget(moveX, moveY);
            }
        }
    }

    // Scan a code region for TextPosition X-value writes in the constructor.
    // The actual encoding is:  66 C7 00 XX XX  (MOV WORD PTR [EAX], imm16)
    // followed 6 bytes later by the Y-field write:  66 C7 40 02 YY YY
    // We validate the Y-write context to avoid false positives.
    int patchConstructorTextX(std::uint8_t* anchor, std::uint16_t oldX, std::uint16_t newX)
    {
        if (anchor == nullptr || oldX == newX) return 0;

        // Constructor is ~24KB. Scan ±16KB around anchor to cover all 3 blocks.
        std::uint8_t* scanStart = anchor - 0x4000;
        constexpr std::size_t kScanSize = 0x8000;
        int count = 0;

        for (std::size_t i = 0; i + 16 < kScanSize; i++)
        {
            std::uint8_t* p = scanStart + i;

            // MOV WORD PTR [EAX], imm16:  66 C7 00 [lo] [hi]
            if (p[0] != 0x66 || p[1] != 0xC7 || p[2] != 0x00) continue;

            // Context: at offset +11, the Y-field write: 66 C7 40 02
            if (p[11] != 0x66 || p[12] != 0xC7 || p[13] != 0x40 || p[14] != 0x02) continue;
            // Context: width and height writes follow with same pattern.
            if (p[23] != 0x66 || p[24] != 0xC7 || p[25] != 0x40 || p[26] != 0x04) continue;
            if (p[35] != 0x66 || p[36] != 0xC7 || p[37] != 0x40 || p[38] != 0x06) continue;

            std::uint16_t imm = *reinterpret_cast<std::uint16_t*>(p + 3);
            if (imm == newX)
            {
                count++;
                continue;
            }
            if (imm != oldX) continue;

            auto val = newX;
            if (Patch(p + 3, reinterpret_cast<BYTE*>(&val), sizeof(val)))
                count++;
        }
        return count;
    }

    int patchConstructorPanelBorder(
        std::uint8_t* anchor,
        std::uint32_t oldX,
        std::uint32_t oldY,
        std::uint32_t oldWidth,
        std::uint32_t oldHeight,
        std::uint32_t newX,
        std::uint32_t newWidth)
    {
        if (anchor == nullptr) return 0;
        if (oldX == newX && oldWidth == newWidth) return 0;

        std::uint8_t* scanStart = anchor - 0x4000;
        constexpr std::size_t kScanSize = 0x8000;
        int count = 0;

        for (std::size_t i = 0; i + 31 < kScanSize; i++)
        {
            std::uint8_t* p = scanStart + i;

            // Border helper pattern from FUN_0064e264:
            // PUSH height; LEA EAX,[EBP+borderTmp]; PUSH EAX; MOV ECX,width; MOV EDX,y; MOV EAX,x; CALL helper
            std::size_t pushSize = 0;
            std::uint32_t currentHeight = 0;
            if (p[0] == 0x6A)
            {
                pushSize = 2;
                currentHeight = p[1];
            }
            else if (p[0] == 0x68)
            {
                pushSize = 5;
                currentHeight = *reinterpret_cast<std::uint32_t*>(p + 1);
            }
            else
            {
                continue;
            }

            if (p[pushSize] != 0x8D || p[pushSize + 1] != 0x85) continue;
            if (p[pushSize + 6] != 0x50) continue;
            if (p[pushSize + 7] != 0xB9 || p[pushSize + 12] != 0xBA || p[pushSize + 17] != 0xB8 ||
                p[pushSize + 22] != 0xE8) continue;

            const auto currentWidth = *reinterpret_cast<std::uint32_t*>(p + pushSize + 8);
            const auto currentY = *reinterpret_cast<std::uint32_t*>(p + pushSize + 13);
            const auto currentX = *reinterpret_cast<std::uint32_t*>(p + pushSize + 18);

            if (currentY != oldY || currentHeight != oldHeight) continue;

            if (currentX == newX && currentWidth == newWidth)
            {
                count++;
                continue;
            }

            if (currentX != oldX || currentWidth != oldWidth) continue;

            auto desiredWidth = newWidth;
            auto desiredX = newX;
            if (!Patch(p + pushSize + 8, reinterpret_cast<BYTE*>(&desiredWidth), sizeof(desiredWidth))) continue;
            if (!Patch(p + pushSize + 18, reinterpret_cast<BYTE*>(&desiredX), sizeof(desiredX))) continue;
            count++;
        }

        return count;
    }

    bool patchImmediate(std::uint8_t* immediateAddress, std::uint32_t oldValue, std::uint32_t newValue, const char* name)
    {
        if (immediateAddress == nullptr)
        {
            Logger::Error("CharacterInfo pre-init patch failed: %s address is null", name);
            return false;
        }

        const auto currentValue = *reinterpret_cast<std::uint32_t*>(immediateAddress);
        if (currentValue == newValue)
        {
            Logger::Log("CharacterInfo pre-init patch already applied: %s = 0x%X", name, currentValue);
            return true;
        }
        if (currentValue != oldValue)
        {
            Logger::Error("CharacterInfo pre-init patch mismatch on %s: expected 0x%X got 0x%X", name, oldValue, currentValue);
            return false;
        }

        auto desiredValue = newValue;
        if (!Patch(immediateAddress, reinterpret_cast<BYTE*>(&desiredValue), sizeof(desiredValue)))
        {
            Logger::Error("CharacterInfo pre-init patch write failed for %s", name);
            return false;
        }

        Logger::Log("CharacterInfo pre-init patched %s: 0x%X -> 0x%X", name, oldValue, newValue);
        return true;
    }
}

NewCharacterStandardInfoWidget& NewCharacterStandardInfoWidget::getInstance()
{
    static NewCharacterStandardInfoWidget instance;
    return instance;
}

bool NewCharacterStandardInfoWidget::patchConstructorLayout()
{
    static bool success = false;
    if (success) return true;

    const auto* baseEntry = PatternRegistry::FindImmediatePatch(AddressId::Patch_CharInfoBaseOffset);
    const auto* centerEntry = PatternRegistry::FindImmediatePatch(AddressId::Patch_CharInfoCenterWidth);
    const auto* rightEntry = PatternRegistry::FindImmediatePatch(AddressId::Patch_CharInfoRightPanelX);

    if (baseEntry == nullptr || centerEntry == nullptr || rightEntry == nullptr)
    {
        Logger::Error("CharacterInfo pre-init patch: registry entries missing");
        return false;
    }

    const std::uint32_t newBaseOffset = baseEntry->oldValue + kMainShiftX;
    const std::uint32_t newCenterWidth = centerEntry->oldValue + kCenterPanelGrowX;
    const std::uint32_t newRightPanelX = rightEntry->oldValue + kRightSectionShiftX;
    const std::uint32_t newStatsPanelX = kOrigLeftPanelX + kLeftStatsPanelLeftInsetX;
    const std::uint32_t newStatsPanelWidth =
        kOrigLeftPanelWidth + kLeftSectionGrowX - kLeftStatsPanelLeftInsetX - kLeftStatsPanelRightInsetX;
    const std::uint32_t newReputationGroupX =
        kOrigLeftPanelX + ((kOrigLeftPanelWidth + kLeftSectionGrowX - kOrigReputationGroupWidth) / 2);
    const std::uint32_t newReputationValueX = newReputationGroupX + kOrigReputationRightOffsetX;
    const std::uint32_t newReputationIconX = newReputationValueX - kOrigReputationIconGapToValueX;

    auto* baseOffsetInsn = findPatternByImmediate(baseEntry->bytes, baseEntry->mask, baseEntry->immediateOffset, baseEntry->oldValue, newBaseOffset);
    auto* centerWidthInsn = findPatternByImmediate(centerEntry->bytes, centerEntry->mask, centerEntry->immediateOffset, centerEntry->oldValue, newCenterWidth);
    auto* rightPanelXInsn = findPatternByImmediate(rightEntry->bytes, rightEntry->mask, rightEntry->immediateOffset, rightEntry->oldValue, newRightPanelX);

    if (baseOffsetInsn == nullptr || centerWidthInsn == nullptr || rightPanelXInsn == nullptr)
    {
        Logger::Error("CharacterInfo pre-init patch scan failed: base=%p center=%p right=%p",
            baseOffsetInsn, centerWidthInsn, rightPanelXInsn);
        return false;
    }

    Logger::Log("CharacterInfo pre-init scan: base=%p center=%p right=%p",
        baseOffsetInsn, centerWidthInsn, rightPanelXInsn);

    const bool patchedBaseOffset = patchImmediate(baseOffsetInsn + baseEntry->immediateOffset, baseEntry->oldValue, newBaseOffset, "baseOffset");
    const bool patchedCenterWidth = patchImmediate(centerWidthInsn + centerEntry->immediateOffset, centerEntry->oldValue, newCenterWidth, "centerWidth");
    const bool patchedRightPanelX = patchImmediate(rightPanelXInsn + rightEntry->immediateOffset, rightEntry->oldValue, newRightPanelX, "rightPanelX");

    // Patch TextPosition X coordinates in all 3 constructor blocks.
    const std::uint16_t newStatX = kOrigStatX + kTextPositionShiftX;
    const std::uint16_t newIndentedX = kOrigIndentedX + kTextPositionShiftX;
    const std::uint16_t newBottomLeftX = kOrigBottomLeftX + kTextPositionShiftX;
    const std::uint16_t newBottomRightX = kOrigBottomRightX + kTextPositionShiftX;

    int textPatches = 0;
    textPatches += patchConstructorTextX(baseOffsetInsn, kOrigStatX, newStatX);
    textPatches += patchConstructorTextX(baseOffsetInsn, kOrigIndentedX, newIndentedX);
    textPatches += patchConstructorTextX(baseOffsetInsn, kOrigBottomLeftX, newBottomLeftX);
    textPatches += patchConstructorTextX(baseOffsetInsn, kOrigBottomRightX, newBottomRightX);

    Logger::Log("CharacterInfo text position patches: %d (stat=0x%X indent=0x%X bLeft=0x%X bRight=0x%X)",
        textPatches, newStatX, newIndentedX, newBottomLeftX, newBottomRightX);

    const int statsPanelBorderPatches = patchConstructorPanelBorder(
        baseOffsetInsn,
        kOrigStatsPanelX,
        kOrigStatsPanelY,
        kOrigStatsPanelWidth,
        kOrigStatsPanelHeight,
        newStatsPanelX,
        newStatsPanelWidth);

    Logger::Log("CharacterInfo bottom stats panel border patches: %d (x=0x%X width=0x%X)",
        statsPanelBorderPatches, newStatsPanelX, newStatsPanelWidth);

    const int reputationIconBorderPatches = patchConstructorPanelBorder(
        baseOffsetInsn,
        kOrigReputationIconX,
        kOrigReputationIconY,
        kOrigReputationIconWidth,
        kOrigReputationIconHeight,
        newReputationIconX,
        kOrigReputationIconWidth);

    Logger::Log("CharacterInfo reputation icon border patches: %d (x=0x%X)",
        reputationIconBorderPatches, newReputationIconX);

    success = patchedBaseOffset &&
        patchedCenterWidth &&
        patchedRightPanelX &&
        (statsPanelBorderPatches > 0) &&
        (reputationIconBorderPatches > 0);
    return success;
}

void NewCharacterStandardInfoWidget::tick()
{
    if (characterStandardInfoWidget == nullptr)
    {
        getAddresses();
        if (characterStandardInfoWidget == nullptr) return;
    }

    if (!characterStandardInfoWidget->isVisible()) return;
    if (getCurrentTabIndex() != kCharacterTabIndex) return;

    makeBeautiful();
    refreshDynamicCompanionTextLayout(characterStandardInfoWidget);
}

uint8_t NewCharacterStandardInfoWidget::getCurrentTabIndex() const
{
    if (characterStandardInfoWidget == nullptr) return 0xFF;
    return *(uint8_t*)((uintptr_t)characterStandardInfoWidget + kCurrentTabOffset);
}

void NewCharacterStandardInfoWidget::makeBeautiful()
{
    if (characterStandardInfoWidget == nullptr)
    {
        getAddresses();
        if (characterStandardInfoWidget == nullptr) return;
    }

    const auto widgetAddress = reinterpret_cast<uintptr_t>(characterStandardInfoWidget);
    if (beautifiedWidget == widgetAddress) return;

    if (characterStandardInfoWidget->getWidth() < (kDefaultWidth + kMainShiftX))
    {
        makeMainWidgetBeautiful();
    }
    expandInfoLabelCanvases(characterStandardInfoWidget);
    makeCharacterWidgetBeautiful();
    makeCompanionWidgetsBeautiful();
    beautifiedWidget = widgetAddress;
}

TGameRootWidget* NewCharacterStandardInfoWidget::getGameRootWidget()
{
    if (characterStandardInfoWidget == nullptr)
    {
        getAddresses();
        if (characterStandardInfoWidget == nullptr) return nullptr;
    }
    return (TGameRootWidget*)characterStandardInfoWidget->getParent();
}

void NewCharacterStandardInfoWidget::makeMainWidgetBeautiful()
{
    static const uint32_t panelVTable = ClassSearcher::GetClassInfoFromName("TEWCustomPanelWidget").GetVTable();
    static const uint32_t buttonVTable = ClassSearcher::GetClassInfoFromName("TEWGraphicButtonWidget").GetVTable();

    auto* closeButton = readPtr<TEWGraphicButtonWidget>(characterStandardInfoWidget, kCloseButtonOffset);
    auto* questionButton = readPtr<TEWGraphicButtonWidget>(characterStandardInfoWidget, kQuestionButtonOffset);
    auto* centerPanel = readPtr<TEWCustomPanelWidget>(characterStandardInfoWidget, kCenterPanelOffset);
    auto* rightPanel = readPtr<TEWCustomPanelWidget>(characterStandardInfoWidget, kRightPanelOffset);

    const int oldMainWidth = characterStandardInfoWidget->getWidth();
    const int oldCenterWidth = centerPanel != nullptr ? centerPanel->getWidth() : 0;

    characterStandardInfoWidget->incrementSize(kMainShiftX, 0);

    if (isWidgetType(closeButton, buttonVTable)) closeButton->moveWidget(kMainShiftX, 0);
    if (isWidgetType(questionButton, buttonVTable)) questionButton->moveWidget(kMainShiftX, 0);
    if (isWidgetType(rightPanel, panelVTable)) rightPanel->moveWidget(kRightSectionShiftX, 0);
    if (isWidgetType(centerPanel, panelVTable)) centerPanel->incrementSize(kCenterPanelGrowX, 0);

    auto* coloredLabels = readPtr<TEWLabels>(characterStandardInfoWidget, kColoredLabelsOffset);
    auto* playerInfoLabels = readPtr<TEWLabels>(characterStandardInfoWidget, kPlayerInfoLabelsOffset);
    auto* partnerInfoLabels = readPtr<TEWLabels>(characterStandardInfoWidget, kPartnerInfoLabelsOffset);
    auto* petInfoLabels = readPtr<TEWLabels>(characterStandardInfoWidget, kPetInfoLabelsOffset);

    if (coloredLabels != nullptr) coloredLabels->incrementSize(kMainShiftX, 0);
    if (playerInfoLabels != nullptr) playerInfoLabels->incrementSize(kMainShiftX, 0);
    if (partnerInfoLabels != nullptr) partnerInfoLabels->incrementSize(kMainShiftX, 0);
    if (petInfoLabels != nullptr) petInfoLabels->incrementSize(kMainShiftX, 0);

    Logger::Log("CharacterInfo resize main=%d->%d center=%d->%d",
        oldMainWidth,
        characterStandardInfoWidget->getWidth(),
        oldCenterWidth,
        centerPanel != nullptr ? centerPanel->getWidth() : 0);
}

void NewCharacterStandardInfoWidget::makeCharacterWidgetBeautiful()
{
    beautifyLeftAndCenterPanels(characterStandardInfoWidget);

    auto* equipmentWidgets = (TLBSWidget**)((uintptr_t)characterStandardInfoWidget + kEquipmentWidgetsOffset);
    for (int i = 0; i < kEquipmentWidgetCount; i++)
    {
        if (equipmentWidgets[i] != nullptr)
        {
            equipmentWidgets[i]->moveWidget(kRightSectionShiftX, 0);
        }
    }

    auto* spGlowEffect1 = readPtr<TEWControlWidgetEX>(characterStandardInfoWidget, kSpGlowEffect1Offset);
    auto* spGlowEffect2 = readPtr<TEWControlWidgetEX>(characterStandardInfoWidget, kSpGlowEffect2Offset);
    if (spGlowEffect1 != nullptr) spGlowEffect1->moveWidget(kRightSectionShiftX, 0);
    if (spGlowEffect2 != nullptr) spGlowEffect2->moveWidget(kRightSectionShiftX, 0);

    auto* coloredLabels = readPtr<TEWLabels>(characterStandardInfoWidget, kColoredLabelsOffset);
    auto* playerInfoLabels = readPtr<TEWLabels>(characterStandardInfoWidget, kPlayerInfoLabelsOffset);
    recenterLeftTextFallback(characterStandardInfoWidget, coloredLabels);
    recenterLeftTextFallback(characterStandardInfoWidget, playerInfoLabels);
    centerReputationValueGroup(characterStandardInfoWidget, coloredLabels, playerInfoLabels);
    pinMiddleStatIconsToPanelLeft(characterStandardInfoWidget);
    centerMiddleTextFallback(playerInfoLabels);
    centerResistanceIcons(characterStandardInfoWidget);
}

void NewCharacterStandardInfoWidget::makeCompanionWidgetsBeautiful()
{
    static const int kPartnerEquipmentPanelIndices[] = { 0, 1 };
    static const int kPartnerResistancePanelIndices[] = { 2, 3 };
    static const int kPartnerRightColumnPanelIndices[] = { 8, 9 };
    static const int kPartnerSkillPanelIndices[] = { 4, 5, 6 };
    static const int kPartnerSpecialistPanelIndices[] = { 7 };

    beautifyLeftAndCenterPanels(characterStandardInfoWidget);

    auto* partnerInfoLabels = readPtr<TEWLabels>(characterStandardInfoWidget, kPartnerInfoLabelsOffset);
    auto* petInfoLabels = readPtr<TEWLabels>(characterStandardInfoWidget, kPetInfoLabelsOffset);

    recenterMateLeftTextFallback(characterStandardInfoWidget, partnerInfoLabels);
    recenterMateLeftTextFallback(characterStandardInfoWidget, petInfoLabels);
    centerMiddleTextFallback(petInfoLabels);

    pinMateStatIconsToPanelLeft(characterStandardInfoWidget, kPartnerStatIconsBaseOffset);
    pinMateStatIconsToPanelLeft(characterStandardInfoWidget, kPetStatIconsBaseOffset);
    centerMateResistanceIcons(characterStandardInfoWidget, kPartnerStatIconsBaseOffset);
    centerMateResistanceIcons(characterStandardInfoWidget, kPetStatIconsBaseOffset);

    moveWidgetArrayIfInOldRightSection(characterStandardInfoWidget, kPartnerEquipmentIconsBaseOffset, kPartnerEquipmentIconCount);
    moveWidgetArrayIfInOldRightSection(characterStandardInfoWidget, kPartnerTopWidgetsBaseOffset, kPartnerTopWidgetCount);
    moveWidgetArrayIfInOldRightSection(characterStandardInfoWidget, kPartnerEquipmentPanelsBaseOffset, kPartnerEquipmentPanelCount);
    moveWidgetArrayIfInOldRightSection(characterStandardInfoWidget, kPartnerLowerRightIconsBaseOffset, kPartnerLowerRightIconCount);
    moveWidgetArrayIfInOldRightSection(characterStandardInfoWidget, kPartnerRightPanelsBaseOffset, kPartnerRightPanelCount);
    moveWidgetArrayIfInOldRightSection(characterStandardInfoWidget, kPartnerSpecialistIconsBaseOffset, kPartnerSpecialistIconCount);
    moveWidgetArrayIfInOldRightSection(characterStandardInfoWidget, kPartnerRightValueLabelsBaseOffset, kPartnerRightValueLabelCount);
    moveWidgetArrayIfInOldRightSection(characterStandardInfoWidget, kPartnerRightColumnIconsBaseOffset, kPartnerRightColumnIconCount);
    moveWidgetArrayIfInOldRightSection(characterStandardInfoWidget, kPartnerRightButtonsBaseOffset, kPartnerRightButtonCount);
    moveWidgetArrayIfInOldRightSection(characterStandardInfoWidget, kPartnerLowerRightButtonsBaseOffset, kPartnerLowerRightButtonCount);
    moveWidgetArrayIfInOldRightSection(characterStandardInfoWidget, kPartnerUpperRightIconsBaseOffset, kPartnerUpperRightIconCount);
    moveWidgetArrayIfInOldRightSection(characterStandardInfoWidget, kPartnerSkillIconsBaseOffset, kPartnerSkillIconCount);

    alignPartnerInfoTextFallback(characterStandardInfoWidget, partnerInfoLabels);

    alignVisiblePartnerIconsToPanels(
        characterStandardInfoWidget,
        kPartnerUpperRightIconsBaseOffset,
        kPartnerUpperRightIconCount,
        kPartnerEquipmentPanelIndices,
        2,
        false);
    alignVisiblePartnerIconsToPanels(
        characterStandardInfoWidget,
        kPartnerSkillIconsBaseOffset,
        kPartnerSkillIconCount,
        kPartnerResistancePanelIndices,
        2,
        false);
    alignVisiblePartnerIconsToPanels(
        characterStandardInfoWidget,
        kPartnerRightColumnIconsBaseOffset,
        kPartnerRightColumnIconCount,
        kPartnerRightColumnPanelIndices,
        2,
        false);
    alignVisiblePartnerIconsToPanels(
        characterStandardInfoWidget,
        kPartnerLowerRightIconsBaseOffset,
        kPartnerLowerRightIconCount,
        kPartnerSkillPanelIndices,
        3,
        false);
    alignVisiblePartnerIconsToPanels(
        characterStandardInfoWidget,
        kPartnerSpecialistIconsBaseOffset,
        kPartnerSpecialistIconCount,
        kPartnerSpecialistPanelIndices,
        1,
        true);

    centerPartnerDropdownFallback(characterStandardInfoWidget);
}

NewCharacterStandardInfoWidget::NewCharacterStandardInfoWidget()
    : characterStandardInfoWidget(nullptr)
    , beautifiedWidget(0)
{
    patchConstructorLayout();
}

void NewCharacterStandardInfoWidget::getAddresses()
{
    characterStandardInfoWidget = AddressBook::Get().Get<TNTNewCharacterStandardInfoWidget*>(AddressId::Widget_TNTNewCharacterStandardInfoWidget);
    if (characterStandardInfoWidget == nullptr)
        Logger::Log("Failed to resolve TNTNewCharacterStandardInfoWidget");
}
