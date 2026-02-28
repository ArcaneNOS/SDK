#pragma once

#include "Api/DelphiClasses/TNTDragIconWidget.h"
#include "Api/Properties/Graphical/Border.h"
#include "Api/Properties/Graphical/IconProperties.h"

#include <cstdint>

class DraggableSlot
{
public:
	struct SlotSetup
	{
		int16_t slotType{ 0xD };
		int16_t slotSubType{ 0 };
		int16_t slotIndex{ 0 };
		uint8_t gridBehavior{ 0 };
		bool acceptDrop{ true };
		bool dragEnabled{ false };
		bool setNativeActiveFlag{ true };
	};

	virtual ~DraggableSlot() = default;

protected:
	[[nodiscard]] TNTDragIconWidget* createTopDragSlot(TLBSWidget* parent, Border border) const noexcept;
	[[nodiscard]] bool configureTopDragSlot(TNTIconWidget* slot, const SlotSetup& setup) const noexcept;
	[[nodiscard]] static IconProperties* cloneIconProperties(const IconProperties* source) noexcept;

	[[nodiscard]] virtual const char* dragSlotLogTag() const noexcept = 0;
	[[nodiscard]] virtual TNTDragIconWidget* getTopDragSlotWidget() const noexcept = 0;
	virtual void onTopDragSlotDrop(TNTDragIconWidget* slot, TNTIconWidget* senderWidget, IconProperties* sourceIcon) = 0;
	virtual void onTopDragSlotClickRelease(TNTDragIconWidget* slot, void* sender) noexcept;

private:
	void handleDrop(void* sender, uint32_t retAddr, uint32_t stk0, uint32_t stk1, uint32_t stk2) noexcept;
	void handleClickRelease(void* sender) noexcept;

	static void __cdecl onDropImpl(void* ctx, void* sender, uint32_t retAddr, uint32_t stk0, uint32_t stk1, uint32_t stk2) noexcept;
	static void __cdecl onClickImpl(void* ctx, void* sender) noexcept;
	friend void __cdecl DraggableSlotOnDropThunkImpl(void* ctx, void* sender, uint32_t retAddr, uint32_t stk0, uint32_t stk1, uint32_t stk2) noexcept;
	friend void __cdecl DraggableSlotOnClickThunkImpl(void* ctx, void* sender) noexcept;

	static uintptr_t findNativeDragIconCtor() noexcept;
	static uintptr_t resolveNativeDragIconVmt() noexcept;
	static void ensureCtorResolved() noexcept;
	static TNTDragIconWidget* delphiCreateNativeDragIconWidget() noexcept;
};
