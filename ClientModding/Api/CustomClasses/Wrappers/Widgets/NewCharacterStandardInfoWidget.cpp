#include "NewCharacterStandardInfoWidget.h"
#include "../../../../MemoryHelper/PatternScan.h"
#include "../../../../MemoryHelper/Patch.h"
#include "../../../../Utils/Logger.h"
#include <cstddef>
#include <cstdint>

namespace
{
    constexpr int kDefaultWidth = 0x251; // 593 from FUN_0064e264 root border.
    constexpr int kMainShiftX = 80;
    constexpr int kRightSectionShiftX = kMainShiftX + 36; // keep right panel close to new right border.
    constexpr int kCharacterTabIndex = 0;

    constexpr uintptr_t kCurrentTabOffset = 0x2D4; // validated in FUN_0065a554.
    constexpr uintptr_t kCloseButtonOffset = 0xC8;
    constexpr uintptr_t kQuestionButtonOffset = 0xCC;
    constexpr uintptr_t kPlayerInfoLabelsOffset = 0xEC;
    constexpr uintptr_t kEquipmentWidgetsOffset = 0xF0; // 18 controls + 18 icons.
    constexpr uintptr_t kCenterPanelOffset = 0xA218;
    constexpr uintptr_t kRightPanelOffset = 0xA21C;
    constexpr uintptr_t kSpGlowEffect1Offset = 0xA224;
    constexpr uintptr_t kSpGlowEffect2Offset = 0xA228;
    constexpr uintptr_t kPlayerStatIconsBaseOffset = 0x248; // FUN_00659f40: 15 middle icons, skips 2 and 5.
    constexpr int kResistanceIconStartIndex = 11; // last 4 entries in the 15-item icon array.

    constexpr int kEquipmentWidgetCount = 18 * 2;
    constexpr std::uint16_t kMiddleTextMinX = 0x100;
    constexpr std::uint16_t kMiddleTextMaxX = 0x190;

    // Uniform shift for center-column text X positions: half the panel expansion.
    constexpr std::int16_t kTextPositionShiftX = kRightSectionShiftX / 2; // 58

    // Original center-column text X coordinates (from constructor FUN_0064e264).
    constexpr std::uint16_t kOrigStatX = 0x10D; // 269 - most stat values
    constexpr std::uint16_t kOrigIndentedX = 0x102; // 258 - indented stat rows
    constexpr std::uint16_t kOrigBottomLeftX = 0x10A; // 266 - bottom-left pair
    constexpr std::uint16_t kOrigBottomRightX = 0x14C; // 332 - bottom-right pair

    constexpr std::uint32_t kConstructorBaseOffsetOld = 0x1D;
    constexpr std::uint32_t kConstructorCenterWidthOld = 0x8F;
    constexpr std::uint32_t kConstructorRightPanelXOld = 0x17D;

    // Anchored from FUN_0064e264 blocks around 0x0064E2B9 / 0x0064E530 / 0x0064E5B7.
    // Compact signatures: wildcard only patch immediates and rel32 call targets.
    constexpr const char* kConstructorBaseOffsetPattern =
        "\xC7\x45\xE8\x00\x00\x00\x00\x68\xBB\x01\x00\x00\x8D\x85\xD8\xFD\xFF\xFF\x50\x8B\x4D\xE8\x81\xC1\x34\x02\x00\x00";
    constexpr const char* kConstructorBaseOffsetMask = "xxx????xxxxxxxxxxxxxxxxxxxxx";
    constexpr std::size_t kConstructorBaseOffsetImmediateOffset = 3;

    constexpr const char* kConstructorCenterWidthPattern =
        "\x68\x2D\x01\x00\x00\x8D\x85\xD8\xFD\xFF\xFF\x50\xB9\x00\x00\x00\x00\xBA\x2B\x00\x00\x00\xB8\xED\x00\x00\x00\xE8\x00\x00\x00\x00";
    constexpr const char* kConstructorCenterWidthMask = "xxxxxxxxxxxxx????xxxxxxxxxxx????";
    constexpr std::size_t kConstructorCenterWidthImmediateOffset = 13;

    constexpr const char* kConstructorRightPanelXPattern =
        "\x68\x2D\x01\x00\x00\x8D\x85\xD8\xFD\xFF\xFF\x50\xB9\xA8\x00\x00\x00\xBA\x2B\x00\x00\x00\xB8\x00\x00\x00\x00\xE8\x00\x00\x00\x00";
    constexpr const char* kConstructorRightPanelXMask = "xxxxxxxxxxxxxxxxxxxxxxx????x????";
    constexpr std::size_t kConstructorRightPanelXImmediateOffset = 23;

    template <typename T>
    inline T* readPtr(void* base, uintptr_t offset)
    {
        return *(T**)((uintptr_t)base + offset);
    }

    inline bool isWidgetType(TLBSWidget* widget, uint32_t expectedVTable)
    {
        return widget != nullptr && widget->getVTable() == expectedVTable;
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

    const std::uint32_t newBaseOffset = kConstructorBaseOffsetOld + kMainShiftX;
    const std::uint32_t newCenterWidth = kConstructorCenterWidthOld + kRightSectionShiftX;
    const std::uint32_t newRightPanelX = kConstructorRightPanelXOld + kRightSectionShiftX;

    auto* baseOffsetInsn = findPatternByImmediate(kConstructorBaseOffsetPattern, kConstructorBaseOffsetMask, kConstructorBaseOffsetImmediateOffset, kConstructorBaseOffsetOld, newBaseOffset);
    auto* centerWidthInsn = findPatternByImmediate(kConstructorCenterWidthPattern, kConstructorCenterWidthMask, kConstructorCenterWidthImmediateOffset, kConstructorCenterWidthOld, newCenterWidth);
    auto* rightPanelXInsn = findPatternByImmediate(kConstructorRightPanelXPattern, kConstructorRightPanelXMask, kConstructorRightPanelXImmediateOffset, kConstructorRightPanelXOld, newRightPanelX);

    if (baseOffsetInsn == nullptr || centerWidthInsn == nullptr || rightPanelXInsn == nullptr)
    {
        Logger::Error("CharacterInfo pre-init patch scan failed: base=%p center=%p right=%p",
            baseOffsetInsn, centerWidthInsn, rightPanelXInsn);
        return false;
    }

    Logger::Log("CharacterInfo pre-init scan: base=%p center=%p right=%p",
        baseOffsetInsn, centerWidthInsn, rightPanelXInsn);

    const bool patchedBaseOffset = patchImmediate(baseOffsetInsn + kConstructorBaseOffsetImmediateOffset, kConstructorBaseOffsetOld, newBaseOffset, "baseOffset");
    const bool patchedCenterWidth = patchImmediate(centerWidthInsn + kConstructorCenterWidthImmediateOffset, kConstructorCenterWidthOld, newCenterWidth, "centerWidth");
    const bool patchedRightPanelX = patchImmediate(rightPanelXInsn + kConstructorRightPanelXImmediateOffset, kConstructorRightPanelXOld, newRightPanelX, "rightPanelX");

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

    success = patchedBaseOffset && patchedCenterWidth && patchedRightPanelX;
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
    makeCharacterWidgetBeautiful();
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
    if (isWidgetType(centerPanel, panelVTable)) centerPanel->incrementSize(kRightSectionShiftX, 0);

    Logger::Log("CharacterInfo resize main=%d->%d center=%d->%d",
        oldMainWidth,
        characterStandardInfoWidget->getWidth(),
        oldCenterWidth,
        centerPanel != nullptr ? centerPanel->getWidth() : 0);
}

void NewCharacterStandardInfoWidget::makeCharacterWidgetBeautiful()
{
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

    auto* playerInfoLabels = readPtr<TEWLabels>(characterStandardInfoWidget, kPlayerInfoLabelsOffset);
    centerMiddleTextFallback(playerInfoLabels);
    centerResistanceIcons(characterStandardInfoWidget);
}

NewCharacterStandardInfoWidget::NewCharacterStandardInfoWidget()
    : characterStandardInfoWidget(nullptr)
    , beautifiedWidget(0)
{
    patchConstructorLayout();
}

void NewCharacterStandardInfoWidget::getAddresses()
{
    auto address = PatternScan(
        "\xA1\x00\x00\x00\x00\xE8\x00\x00\x00\x00\x66\xBA\x24\x00\xA1\x00\x00\x00\x00\xE8\x00\x00\x00\x00",
        "x????x????xxxxx????x????", 1);

    if (address == nullptr)
    {
        characterStandardInfoWidget = nullptr;
        Logger::Log("Failed to resolve TNTNewCharacterStandardInfoWidget");
        return;
    }

    characterStandardInfoWidget = **(TNTNewCharacterStandardInfoWidget***)address;
}
