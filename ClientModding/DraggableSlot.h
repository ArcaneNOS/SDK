#pragma once

#include "Api/DelphiClasses/TNTDragIconWidget.h"
#include "Api/Properties/Graphical/Border.h"
#include "Api/Properties/Graphical/IconProperties.h"

#include <cstdint>

class PacketManager;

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
		bool enableEqInfoOnRightClick{ false };
		int16_t eqInfoType{ 1 };
		int16_t eqInfoInitialSourceSlot{ -1 };
		PacketManager* eqInfoPacketManager{ nullptr };
		TLBSWidget* eqInfoAnchorWidget{ nullptr };
	};

	virtual ~DraggableSlot() = default;

protected:
	[[nodiscard]] TNTDragIconWidget* createTopDragSlot(TLBSWidget* parent, Border border) const noexcept;
	[[nodiscard]] bool configureTopDragSlot(TNTIconWidget* slot, const SlotSetup& setup) noexcept;
	[[nodiscard]] static IconProperties* cloneIconProperties(const IconProperties* source) noexcept;
	[[nodiscard]] bool hasNativeClickReleaseCallback() const noexcept;
	[[nodiscard]] bool beginRightClickPress(
		bool& wasDownState,
		uint32_t& lastHandledTick,
		uint32_t debounceMs,
		uint32_t* globalLastHandledTick = nullptr,
		uint32_t globalDebounceMs = 0,
		uint32_t* outNowMs = nullptr) const noexcept;
	[[nodiscard]] bool tryGetSlotLocalCursorPos(
		TLBSWidget* anchorWidget,
		TLBSWidget* slotWidget,
		int16_t& outLocalX,
		int16_t& outLocalY) const noexcept;
	[[nodiscard]] bool dispatchNativeDragSlotMouseEvent(
		TNTDragIconWidget* slot,
		uint8_t mouseFlags,
		int16_t mouseX,
		int16_t mouseY,
		bool toggleD2Gate) const noexcept;
	void tickTopDragSlotEqInfoRightClick() noexcept;
	void setTopDragEqInfoSourceSlot(int16_t sourceSlot) noexcept;
	[[nodiscard]] int16_t getTopDragEqInfoSourceSlot() const noexcept;

	[[nodiscard]] virtual const char* dragSlotLogTag() const noexcept = 0;
	[[nodiscard]] virtual TNTDragIconWidget* getTopDragSlotWidget() const noexcept = 0;
	virtual void onTopDragSlotDrop(TNTDragIconWidget* slot, TNTIconWidget* senderWidget, IconProperties* sourceIcon) = 0;
	virtual void onTopDragSlotClickRelease(TNTDragIconWidget* slot, void* sender) noexcept;

private:
	void handleDrop(void* sender, uint32_t retAddr, uint32_t stk0, uint32_t stk1, uint32_t stk2) noexcept;
	void handleClickRelease(void* sender) noexcept;
	static void callClickReleaseCallback(uintptr_t callbackFunc, uintptr_t callbackCtx, void* sender) noexcept;

	static void __cdecl onDropImpl(void* ctx, void* sender, uint32_t retAddr, uint32_t stk0, uint32_t stk1, uint32_t stk2) noexcept;
	static void __cdecl onClickImpl(void* ctx, void* sender) noexcept;
	friend void __cdecl DraggableSlotOnDropThunkImpl(void* ctx, void* sender, uint32_t retAddr, uint32_t stk0, uint32_t stk1, uint32_t stk2) noexcept;
	friend void __cdecl DraggableSlotOnClickThunkImpl(void* ctx, void* sender) noexcept;

	static uintptr_t findNativeDragIconCtor() noexcept;
	static uintptr_t resolveNativeDragIconVmt() noexcept;
	static uintptr_t resolveExecutableEntry(uintptr_t fnAddr) noexcept;
	static bool hasDragMouseRightClickSignature(uintptr_t fnAddr) noexcept;
	static uintptr_t resolveDragIconMouseEventMethod() noexcept;
	static void ensureCtorResolved() noexcept;
	static TNTDragIconWidget* delphiCreateNativeDragIconWidget() noexcept;

	uintptr_t nativeClickReleaseFunc_{ 0 };
	uintptr_t nativeClickReleaseCtx_{ 0 };
	bool eqInfoEnabled_{ false };
	bool eqInfoWasRightMouseDown_{ false };
	int16_t eqInfoType_{ 1 };
	int16_t eqInfoSourceSlot_{ -1 };
	PacketManager* eqInfoPacketManager_{ nullptr };
	TLBSWidget* eqInfoAnchorWidget_{ nullptr };
};
