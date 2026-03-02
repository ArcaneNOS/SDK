// This file contains inline __asm blocks (Delphi register-convention calls).
// Disable whole-program optimisation for this TU to prevent LTCG ICEs.
#pragma optimize("", off)

#include "DraggableSlot.h"

#include "Api/DelphiClasses/ClassSearcher.h"
#include "Api/Managers/PacketManager/PacketManager.h"
#include "MemoryHelper/HwndGetter.h"
#include <Windows.h>
#include <Psapi.h>
#include <cstring>
#include <string>

void __cdecl DraggableSlotOnDropThunkImpl(
	void* ctx,
	void* sender,
	uint32_t retAddr,
	uint32_t stk0,
	uint32_t stk1,
	uint32_t stk2) noexcept;

void __cdecl DraggableSlotOnClickThunkImpl(void* ctx, void* sender) noexcept;

namespace
{
	// Populated by findNativeDragIconCtor(). Non-const so it has an address
	// for indirect CALL in the naked asm thunk.
	uintptr_t sFnTNTDragIconWidgetCtor = 0;
	uintptr_t sFnTNTDragIconMouseEvent = 0;

	__declspec(naked) void onDropThunk() noexcept
	{
		__asm
		{
			// On entry: EAX=ctx, EDX=sender, [ESP]=retAddr, [ESP+4..]=stack args
			// Push everything so DraggableSlotOnDropThunkImpl can inspect the full stack layout
			push [esp+12]   // stk2
			push [esp+12]   // stk1 (shifted by our push)
			push [esp+12]   // stk0 (shifted by 2 pushes)
			push [esp+12]   // retAddr (shifted by 3 pushes)
			push edx        // sender
			push eax        // ctx
			call DraggableSlotOnDropThunkImpl
			add esp, 24     // clean 6 args
			ret 4           // clean one stack param (Delphi stdcall convention)
		}
	}

	__declspec(naked) void onClickThunk() noexcept
	{
		__asm
		{
			push edx
			push eax
			call DraggableSlotOnClickThunkImpl
			add esp, 8
			ret
		}
	}

	__declspec(naked) TNTDragIconWidget* __cdecl rawDelphiCtorCall(void* klass) noexcept
	{
		__asm
		{
			mov eax, [esp+4]                  // EAX = klass (class reference)
			xor edx, edx
			mov dl, 1                         // DL  = 1 (allocate new instance)
			xor ecx, ecx                      // ECX = 0 (null parent)
			call [sFnTNTDragIconWidgetCtor]   // Delphi register-call ctor
			ret                               // EAX = new instance
		}
	}

	static __declspec(noinline) void delphiCallClickReleaseCallback(
		uintptr_t callbackFunc,
		uintptr_t callbackCtx,
		void* sender) noexcept
	{
		if (callbackFunc == 0)
			return;

		__asm
		{
			push ebx
			push esi
			push edi
			mov eax, callbackCtx
			mov edx, sender
			call callbackFunc
			pop edi
			pop esi
			pop ebx
		}
	}
}

IconProperties* DraggableSlot::cloneIconProperties(const IconProperties* source) noexcept
{
	if (source == nullptr)
		return nullptr;

	auto* copy = new IconProperties();
	if (copy == nullptr)
		return nullptr;

	std::memcpy(copy, source, sizeof(IconProperties));
	return copy;
}

bool DraggableSlot::hasNativeClickReleaseCallback() const noexcept
{
	return nativeClickReleaseFunc_ != 0;
}

bool DraggableSlot::beginRightClickPress(
	bool& wasDownState,
	uint32_t& lastHandledTick,
	uint32_t debounceMs,
	uint32_t* globalLastHandledTick,
	uint32_t globalDebounceMs,
	uint32_t* outNowMs) const noexcept
{
	const bool isRightDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
	const bool wasDown = wasDownState;
	wasDownState = isRightDown;

	if (!isRightDown || wasDown)
		return false;

	const uint32_t nowMs = GetTickCount();
	if (outNowMs != nullptr)
		*outNowMs = nowMs;

	if (lastHandledTick != 0 && (nowMs - lastHandledTick) < debounceMs)
		return false;

	if (globalLastHandledTick != nullptr &&
		*globalLastHandledTick != 0 &&
		(nowMs - *globalLastHandledTick) < globalDebounceMs)
	{
		return false;
	}

	return true;
}

bool DraggableSlot::tryGetSlotLocalCursorPos(
	TLBSWidget* anchorWidget,
	TLBSWidget* slotWidget,
	int16_t& outLocalX,
	int16_t& outLocalY) const noexcept
{
	if (anchorWidget == nullptr || slotWidget == nullptr)
		return false;

	POINT cursorPos{};
	if (!GetCursorPos(&cursorPos))
		return false;

	HWND gameWnd = getHwnd();
	if (gameWnd == nullptr || !ScreenToClient(gameWnd, &cursorPos))
		return false;

	const Border anchorBorder = anchorWidget->getBorder();
	const Border slotBorder = slotWidget->getBorder();
	const int absLeft = anchorBorder.topLeftX + slotBorder.topLeftX;
	const int absTop = anchorBorder.topLeftY + slotBorder.topLeftY;
	const int absRight = anchorBorder.topLeftX + slotBorder.botRightX;
	const int absBottom = anchorBorder.topLeftY + slotBorder.botRightY;

	if (cursorPos.x < absLeft || cursorPos.x > absRight ||
		cursorPos.y < absTop || cursorPos.y > absBottom)
	{
		return false;
	}

	outLocalX = static_cast<int16_t>(cursorPos.x - absLeft);
	outLocalY = static_cast<int16_t>(cursorPos.y - absTop);
	return true;
}

bool DraggableSlot::dispatchNativeDragSlotMouseEvent(
	TNTDragIconWidget* slot,
	uint8_t mouseFlags,
	int16_t mouseX,
	int16_t mouseY,
	bool toggleD2Gate) const noexcept
{
	if (slot == nullptr)
		return false;

	const uintptr_t fnAddr = resolveDragIconMouseEventMethod();
	if (fnAddr == 0)
		return false;

	uint8_t prevD2 = 0;
	auto* slotRaw = reinterpret_cast<uint8_t*>(slot);
	if (toggleD2Gate)
	{
		prevD2 = slotRaw[0xD2];
		slotRaw[0xD2] = 1;
	}

	const int32_t mouseYArg = static_cast<int32_t>(mouseY);
	bool called = false;
	__try
	{
		__asm
		{
			mov eax, slot
			movzx edx, mouseFlags
			movsx ecx, mouseX
			push mouseYArg
			call dword ptr [fnAddr]
		}
		called = true;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		called = false;
	}

	if (toggleD2Gate)
		slotRaw[0xD2] = prevD2;

	return called;
}

void DraggableSlot::tickTopDragSlotEqInfoRightClick() noexcept
{
	if (!eqInfoEnabled_)
		return;

	const bool isRightDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
	if (isRightDown && !eqInfoWasRightMouseDown_)
	{
		auto* slot = getTopDragSlotWidget();
		if (slot != nullptr && eqInfoSourceSlot_ >= 0 && slot->getIconProperties() != nullptr)
		{
			TLBSWidget* anchor = eqInfoAnchorWidget_;
			if (anchor == nullptr)
				anchor = slot->getParent();

			int16_t localX = 0;
			int16_t localY = 0;
			if (anchor != nullptr && tryGetSlotLocalCursorPos(anchor, slot, localX, localY))
			{
				(void)localX;
				(void)localY;
				if (eqInfoPacketManager_ != nullptr)
				{
					std::string packet = "eqinfo ";
					packet += std::to_string(static_cast<int>(eqInfoType_));
					packet += " ";
					packet += std::to_string(static_cast<int>(eqInfoSourceSlot_));
					eqInfoPacketManager_->Send(packet);
				}
			}
		}
	}

	eqInfoWasRightMouseDown_ = isRightDown;
}

void DraggableSlot::setTopDragEqInfoSourceSlot(int16_t sourceSlot) noexcept
{
	eqInfoSourceSlot_ = sourceSlot;
}

int16_t DraggableSlot::getTopDragEqInfoSourceSlot() const noexcept
{
	return eqInfoSourceSlot_;
}

void DraggableSlot::onTopDragSlotClickRelease(TNTDragIconWidget* slot, void* sender) noexcept
{
	(void)slot;
	(void)sender;
}

TNTDragIconWidget* DraggableSlot::createTopDragSlot(TLBSWidget* parent, Border border) const noexcept
{
	if (parent == nullptr)
		return nullptr;

	auto* slot = delphiCreateNativeDragIconWidget();
	if (slot == nullptr)
		slot = new TNTDragIconWidget(parent, border);

	if (slot == nullptr)
		return nullptr;

	const int16_t width = static_cast<int16_t>(border.botRightX - border.topLeftX);
	const int16_t height = static_cast<int16_t>(border.botRightY - border.topLeftY);

	// Native ctor was called with nullptr parent to avoid Delphi TList.Add crash.
	// Now manually set position/size and add to our C++ widget tree.
	slot->setWidgetPosition(border.topLeftX, border.topLeftY);
	slot->setWidgetSize(width, height);
	slot->setIconProperties(nullptr); // open empty
	parent->addWidget(slot);
	slot->setVisible(true);

	return slot;
}

bool DraggableSlot::configureTopDragSlot(TNTIconWidget* slot, const SlotSetup& setup) noexcept
{
	if (slot == nullptr)
		return false;

	const uint32_t dragVtable = static_cast<uint32_t>(ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable());
	if (slot->getVTable() != dragVtable)
		return false;

	auto* dragSlot = reinterpret_cast<TNTDragIconWidget*>(slot);
	const uintptr_t ownerCtx = reinterpret_cast<uintptr_t>(this);
	const uintptr_t ourClickThunk = reinterpret_cast<uintptr_t>(&onClickThunk);
	const uintptr_t existingClickFunc = static_cast<uintptr_t>(dragSlot->getClickReleaseCallbackFunc());
	const uintptr_t existingClickCtx = static_cast<uintptr_t>(dragSlot->getClickReleaseCallbackCtx());
	eqInfoEnabled_ = setup.enableEqInfoOnRightClick;
	eqInfoType_ = setup.eqInfoType;
	eqInfoSourceSlot_ = setup.eqInfoInitialSourceSlot;
	eqInfoPacketManager_ = setup.eqInfoPacketManager;
	eqInfoAnchorWidget_ = setup.eqInfoAnchorWidget;
	eqInfoWasRightMouseDown_ = false;

	// Preserve the native click callback so right-click behavior remains identical
	// to TNTItemUpgradeWidget even after installing our thunk.
	if (existingClickFunc != 0 &&
		!(existingClickFunc == ourClickThunk && existingClickCtx == ownerCtx))
	{
		nativeClickReleaseFunc_ = existingClickFunc;
		nativeClickReleaseCtx_ = existingClickCtx;
	}

	dragSlot->setHandlingClick(true);
	dragSlot->setGridBehavior(setup.gridBehavior);
	dragSlot->setAcceptDrop(setup.acceptDrop);
	dragSlot->setDragEnabled(setup.dragEnabled);
	dragSlot->setSlotType(setup.slotType);
	dragSlot->setSlotSubType(setup.slotSubType);
	dragSlot->setSlotIndex(setup.slotIndex);
	if (setup.setNativeActiveFlag)
		*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(dragSlot) + 0xD3) = 1;

	dragSlot->setDropCallback(
		reinterpret_cast<uintptr_t>(&onDropThunk), ownerCtx);
	dragSlot->setClickReleaseCallback(
		ourClickThunk, ownerCtx);

	return true;
}

void DraggableSlot::handleDrop(void* sender, uint32_t retAddr, uint32_t stk0, uint32_t stk1, uint32_t stk2) noexcept
{
	if (sender == nullptr)
		return;

	auto* slot = getTopDragSlotWidget();
	if (slot == nullptr)
		return;

	auto* senderWidget = reinterpret_cast<TNTIconWidget*>(sender);
	IconProperties* sourceIcon = senderWidget->getIconProperties();
	if (sourceIcon == nullptr)
		return;

	// Generic source-slot capture for eqinfo right-click flow.
	if (eqInfoEnabled_)
	{
		eqInfoSourceSlot_ = -1;
		if (!IsBadReadPtr(senderWidget, 0xBA))
			eqInfoSourceSlot_ = *reinterpret_cast<const int16_t*>(
				reinterpret_cast<const uint8_t*>(senderWidget) + 0xB8);
	}

	onTopDragSlotDrop(slot, senderWidget, sourceIcon);
}

void DraggableSlot::handleClickRelease(void* sender) noexcept
{
	auto* slot = getTopDragSlotWidget();

	if (nativeClickReleaseFunc_ != 0)
	{
		__try
		{
			callClickReleaseCallback(nativeClickReleaseFunc_, nativeClickReleaseCtx_, sender);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
		}
	}

	onTopDragSlotClickRelease(slot, sender);
}

void DraggableSlot::callClickReleaseCallback(
	uintptr_t callbackFunc,
	uintptr_t callbackCtx,
	void* sender) noexcept
{
	delphiCallClickReleaseCallback(callbackFunc, callbackCtx, sender);
}

void __cdecl DraggableSlot::onDropImpl(
	void* ctx,
	void* sender,
	uint32_t retAddr,
	uint32_t stk0,
	uint32_t stk1,
	uint32_t stk2) noexcept
{
	if (ctx == nullptr)
		return;

	auto* self = reinterpret_cast<DraggableSlot*>(ctx);
	self->handleDrop(sender, retAddr, stk0, stk1, stk2);
}

void __cdecl DraggableSlotOnDropThunkImpl(
	void* ctx,
	void* sender,
	uint32_t retAddr,
	uint32_t stk0,
	uint32_t stk1,
	uint32_t stk2) noexcept
{
	DraggableSlot::onDropImpl(ctx, sender, retAddr, stk0, stk1, stk2);
}

void __cdecl DraggableSlot::onClickImpl(void* ctx, void* sender) noexcept
{
	if (ctx == nullptr)
		return;

	auto* self = reinterpret_cast<DraggableSlot*>(ctx);
	self->handleClickRelease(sender);
}

void __cdecl DraggableSlotOnClickThunkImpl(void* ctx, void* sender) noexcept
{
	DraggableSlot::onClickImpl(ctx, sender);
}

uintptr_t DraggableSlot::findNativeDragIconCtor() noexcept
{
	const auto& ci = ClassSearcher::GetClassInfoFromName("TNTDragIconWidget");
	const uintptr_t classRefAddr = ci.GetAddressPtrVTable();
	if (classRefAddr == 0)
		return 0;

	MODULEINFO mInfo{};
	HMODULE hExe = GetModuleHandle(nullptr);
	if (!hExe || !GetModuleInformation(GetCurrentProcess(), hExe, &mInfo, sizeof(mInfo)))
		return 0;

	const auto* base = static_cast<const uint8_t*>(mInfo.lpBaseOfDll);
	const size_t size = mInfo.SizeOfImage;

	// Pattern: A1 <classRefAddr_LE> (MOV EAX, [classRefAddr])
	uint8_t pat[5];
	pat[0] = 0xA1;
	std::memcpy(&pat[1], &classRefAddr, 4);

	for (size_t i = 0; i + 10 <= size; ++i)
	{
		if (std::memcmp(base + i, pat, 5) != 0)
			continue;

		// Found MOV EAX,[classRefAddr]. Look for E8 (CALL rel32) within
		// the next 12 bytes (gap for MOV DL / MOV ECX between).
		for (size_t j = 5; j <= 12 && i + j + 5 <= size; ++j)
		{
			if (base[i + j] != 0xE8)
				continue;

			int32_t rel;
			std::memcpy(&rel, &base[i + j + 1], 4);
			uintptr_t target = reinterpret_cast<uintptr_t>(&base[i + j]) + 5 + rel;

			// Sanity: target must be within the module
			uintptr_t modBase = reinterpret_cast<uintptr_t>(base);
			if (target < modBase || target >= modBase + size)
				continue;

			return target;
		}
	}

	return 0;
}

uintptr_t DraggableSlot::resolveNativeDragIconVmt() noexcept
{
	const auto& ci = ClassSearcher::GetClassInfoFromName("TNTDragIconWidget");
	return ci.GetVTable();
}

uintptr_t DraggableSlot::resolveExecutableEntry(uintptr_t fnAddr) noexcept
{
	// VMT methods can be tiny jump thunks depending on client build.
	uintptr_t current = fnAddr;
	for (int hop = 0; hop < 4; ++hop)
	{
		if (current == 0 || IsBadReadPtr(reinterpret_cast<void*>(current), 6))
			return current;

		const auto* c = reinterpret_cast<const uint8_t*>(current);
		// JMP rel32
		if (c[0] == 0xE9)
		{
			const int32_t rel = *reinterpret_cast<const int32_t*>(c + 1);
			current = current + 5 + static_cast<intptr_t>(rel);
			continue;
		}
		// JMP dword ptr [imm32]
		if (c[0] == 0xFF && c[1] == 0x25)
		{
			const uintptr_t ptrAddr = static_cast<uintptr_t>(*reinterpret_cast<const uint32_t*>(c + 2));
			if (ptrAddr == 0 || IsBadReadPtr(reinterpret_cast<void*>(ptrAddr), sizeof(uintptr_t)))
				return current;
			const uintptr_t target = *reinterpret_cast<const uintptr_t*>(ptrAddr);
			if (target == 0)
				return current;
			current = target;
			continue;
		}
		break;
	}
	return current;
}

bool DraggableSlot::hasDragMouseRightClickSignature(uintptr_t fnAddr) noexcept
{
	const uintptr_t body = resolveExecutableEntry(fnAddr);
	static constexpr size_t kScanLen = 0x240;
	if (body == 0 || IsBadReadPtr(reinterpret_cast<void*>(body), 0x40))
		return false;

	__try
	{
		const auto* code = reinterpret_cast<const uint8_t*>(body);
		for (size_t i = 0; i + 4 <= kScanLen; ++i)
		{
			// push 0; mov cl,1 (native right-click route in drag mouse handler)
			if (code[i] == 0x6A && code[i + 1] == 0x00 &&
				code[i + 2] == 0xB1 && code[i + 3] == 0x01)
			{
				return true;
			}
		}
		return false;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		return false;
	}
}

uintptr_t DraggableSlot::resolveDragIconMouseEventMethod() noexcept
{
	if (sFnTNTDragIconMouseEvent != 0)
		return sFnTNTDragIconMouseEvent;

	const uintptr_t dragVtable = static_cast<uintptr_t>(
		ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable());
	if (dragVtable == 0)
		return 0;

	// Auto-detect instead of assuming a fixed VMT slot.
	static constexpr size_t kMaxSlots = 32;
	for (size_t slotIndex = 0; slotIndex < kMaxSlots; ++slotIndex)
	{
		const uintptr_t methodSlot = dragVtable + slotIndex * sizeof(uintptr_t);
		if (IsBadReadPtr(reinterpret_cast<void*>(methodSlot), sizeof(uintptr_t)))
			break;

		const uintptr_t candidate = *reinterpret_cast<const uintptr_t*>(methodSlot);
		if (candidate == 0 || !hasDragMouseRightClickSignature(candidate))
			continue;

		sFnTNTDragIconMouseEvent = candidate;
		return sFnTNTDragIconMouseEvent;
	}

	// Fallback: old assumption.
	const uintptr_t methodSlot = dragVtable + sizeof(uintptr_t);
	if (IsBadReadPtr(reinterpret_cast<void*>(methodSlot), sizeof(uintptr_t)))
		return 0;
	sFnTNTDragIconMouseEvent = *reinterpret_cast<const uintptr_t*>(methodSlot);
	return sFnTNTDragIconMouseEvent;
}

void DraggableSlot::ensureCtorResolved() noexcept
{
	if (sFnTNTDragIconWidgetCtor == 0)
		sFnTNTDragIconWidgetCtor = findNativeDragIconCtor();
}

TNTDragIconWidget* DraggableSlot::delphiCreateNativeDragIconWidget() noexcept
{
	// --- Resolve VMT (class reference) ---
	uintptr_t vmtPtr = resolveNativeDragIconVmt();
	if (vmtPtr == 0)
		return nullptr;

	// --- Find constructor address (once) ---
	ensureCtorResolved();
	if (sFnTNTDragIconWidgetCtor == 0)
		return nullptr;

	void* klass = reinterpret_cast<void*>(vmtPtr);

	TNTDragIconWidget* result = nullptr;
	__try
	{
		result = rawDelphiCtorCall(klass);
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		result = nullptr;
	}

	return result;
}
