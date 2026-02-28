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
			POINT cursorPos;
			if (GetCursorPos(&cursorPos))
			{
				HWND gameWnd = getHwnd();
				if (gameWnd != nullptr && ScreenToClient(gameWnd, &cursorPos))
				{
					TLBSWidget* anchor = eqInfoAnchorWidget_;
					if (anchor == nullptr)
						anchor = slot->getParent();

					if (anchor != nullptr)
					{
						const Border anchorBorder = anchor->getBorder();
						const Border slotBorder = slot->getBorder();
						const int absLeft = anchorBorder.topLeftX + slotBorder.topLeftX;
						const int absTop = anchorBorder.topLeftY + slotBorder.topLeftY;
						const int absRight = anchorBorder.topLeftX + slotBorder.botRightX;
						const int absBottom = anchorBorder.topLeftY + slotBorder.botRightY;

						if (cursorPos.x >= absLeft && cursorPos.x <= absRight &&
							cursorPos.y >= absTop && cursorPos.y <= absBottom)
						{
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
