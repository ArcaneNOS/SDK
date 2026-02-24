#include "NewCharacterStandardInfoWidget.h"
#include "../../../../Resolver/AddressBook.h"
#include "../../../../Resolver/PatternRegistry.h"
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

    const auto* baseEntry = PatternRegistry::FindImmediatePatch(AddressId::Patch_CharInfoBaseOffset);
    const auto* centerEntry = PatternRegistry::FindImmediatePatch(AddressId::Patch_CharInfoCenterWidth);
    const auto* rightEntry = PatternRegistry::FindImmediatePatch(AddressId::Patch_CharInfoRightPanelX);

    if (baseEntry == nullptr || centerEntry == nullptr || rightEntry == nullptr)
    {
        Logger::Error("CharacterInfo pre-init patch: registry entries missing");
        return false;
    }

    const std::uint32_t newBaseOffset = baseEntry->oldValue + kMainShiftX;
    const std::uint32_t newCenterWidth = centerEntry->oldValue + kRightSectionShiftX;
    const std::uint32_t newRightPanelX = rightEntry->oldValue + kRightSectionShiftX;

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
    characterStandardInfoWidget = AddressBook::Get().Get<TNTNewCharacterStandardInfoWidget*>(AddressId::Widget_TNTNewCharacterStandardInfoWidget);
    if (characterStandardInfoWidget == nullptr)
        Logger::Log("Failed to resolve TNTNewCharacterStandardInfoWidget");
}
