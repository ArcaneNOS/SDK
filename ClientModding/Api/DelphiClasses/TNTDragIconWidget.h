#pragma once
#include "TNTIconWidget.h"
#include <cstring>
#pragma pack(push, 1)

class TNTDragIconWidget : public TNTIconWidget
{
public:
	explicit TNTDragIconWidget() {} // Allows deep copy

	// Delphi zeroes all object memory before running constructors.
	// C++ operator new does not, so unknown fields get garbage that
	// breaks the game's drag/drop checks. Override to match Delphi.
	static void* operator new(size_t size)
	{
		void* p = ::operator new(size);
		std::memset(p, 0, size);
		return p;
	}
	static void operator delete(void* p) { ::operator delete(p); }

	TNTDragIconWidget(TLBSWidget* Parent, Border Border, int VTable = ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable())
		: TNTIconWidget(VTable, 0x01, Parent, nullptr, Border)
		, filter(0xFF, 0xFF, 0xFF, 0x8F)
		, useFilter(false)
	{
	}

	// --- Drop callback (0x80 = function, 0x84 = context) ---

	void setDropCallback(uintptr_t func, uintptr_t ctx)
	{
		auto* base = reinterpret_cast<uint8_t*>(this);
		*reinterpret_cast<uintptr_t*>(base + 0x80) = func;
		*reinterpret_cast<uintptr_t*>(base + 0x84) = ctx;
	}
	uintptr_t getDropCallbackFunc() const { return *reinterpret_cast<const uintptr_t*>(reinterpret_cast<const uint8_t*>(this) + 0x80); }
	uintptr_t getDropCallbackCtx() const { return *reinterpret_cast<const uintptr_t*>(reinterpret_cast<const uint8_t*>(this) + 0x84); }

	// --- Click release callback (0x98 = function, 0x9C = context) ---

	void setClickReleaseCallback(uintptr_t func, uintptr_t ctx)
	{
		auto* base = reinterpret_cast<uint8_t*>(this);
		*reinterpret_cast<uintptr_t*>(base + 0x98) = func;
		*reinterpret_cast<uintptr_t*>(base + 0x9C) = ctx;
	}
	uintptr_t getClickReleaseCallbackFunc() const { return *reinterpret_cast<const uintptr_t*>(reinterpret_cast<const uint8_t*>(this) + 0x98); }
	uintptr_t getClickReleaseCallbackCtx() const { return *reinterpret_cast<const uintptr_t*>(reinterpret_cast<const uint8_t*>(this) + 0x9C); }

	// --- Double-click callback (0xA0 = function, 0xA4 = context) ---

	void setDoubleClickCallback(uintptr_t func, uintptr_t ctx)
	{
		auto* base = reinterpret_cast<uint8_t*>(this);
		*reinterpret_cast<uintptr_t*>(base + 0xA0) = func;
		*reinterpret_cast<uintptr_t*>(base + 0xA4) = ctx;
	}
	uintptr_t getDoubleClickCallbackFunc() const { return *reinterpret_cast<const uintptr_t*>(reinterpret_cast<const uint8_t*>(this) + 0xA0); }
	uintptr_t getDoubleClickCallbackCtx() const { return *reinterpret_cast<const uintptr_t*>(reinterpret_cast<const uint8_t*>(this) + 0xA4); }

	// --- Slot type/index ---

	void setSlotType(int16_t type) { *reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(this) + 0xB4) = type; }
	int16_t getSlotType() const { return *reinterpret_cast<const int16_t*>(reinterpret_cast<const uint8_t*>(this) + 0xB4); }

	void setSlotSubType(int16_t subType) { *reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(this) + 0xB6) = subType; }
	int16_t getSlotSubType() const { return *reinterpret_cast<const int16_t*>(reinterpret_cast<const uint8_t*>(this) + 0xB6); }

	void setSlotIndex(int16_t index) { *reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(this) + 0xB8) = index; }
	int16_t getSlotIndex() const { return *reinterpret_cast<const int16_t*>(reinterpret_cast<const uint8_t*>(this) + 0xB8); }

	// Native main-grid slots set this byte to 1 (FUN_00691D44) before enabling drag/drop.
	void setGridBehavior(uint8_t value) { *reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(this) + 0xD0) = value; }
	uint8_t getGridBehavior() const { return *reinterpret_cast<const uint8_t*>(reinterpret_cast<const uint8_t*>(this) + 0xD0); }

	// --- Drag/drop flags ---
	// 0xD1 is not a generic "enable drag" flag.
	// Native drag-slot ctor (FUN_0073A770) initializes 0xD1 to 0 and 0xD2 to 1.
	// Forcing 0xD1 to 1 can make drops fail in some native UI flows.
	void setDragEnabled(bool enabled) { *reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(this) + 0xD1) = enabled ? 1 : 0; }
	bool isDragEnabled() const { return *reinterpret_cast<const uint8_t*>(reinterpret_cast<const uint8_t*>(this) + 0xD1) != 0; }

	void setAcceptDrop(bool accept) { *reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(this) + 0xD2) = accept ? 1 : 0; }
	bool isAcceptDrop() const { return *reinterpret_cast<const uint8_t*>(reinterpret_cast<const uint8_t*>(this) + 0xD2) != 0; }

	void setNativeActiveFlag(bool active) { *reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(this) + 0xD3) = active ? 1 : 0; }
	bool hasNativeActiveFlag() const { return *reinterpret_cast<const uint8_t*>(reinterpret_cast<const uint8_t*>(this) + 0xD3) != 0; }

	// --- Filter ---

	void setFilter(Bgra Filter) { filter = Filter; }
	Bgra getFilter() const { return filter; }

	void setUseFilter(bool UseFilter) { useFilter = UseFilter; }
	bool isUsingFilter() const { return useFilter; }

	// --- Helpers ---

	void clearCallbacks()
	{
		setDropCallback(0, 0);
		setClickReleaseCallback(0, 0);
		setDoubleClickCallback(0, 0);
	}

	void clearItem()
	{
		setIconProperties(nullptr);
	}

protected:
	char unknown21[4];		// 0xD4
	Bgra filter;			// 0xD8
	bool useFilter;			// 0xDC
	char unknown22[39];		// 0xDD
};
static_assert(sizeof(TNTDragIconWidget) == 0x104, "TNTDragIconWidget does not have a size of 0x104.");

#pragma pack(pop)
