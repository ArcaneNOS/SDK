// This file contains inline __asm blocks (Delphi register-convention calls).
// Disable whole-program optimisation for this TU to prevent LTCG ICEs.
#pragma optimize("", off)

#include "ArkWidget.h"
#include "ItemImageIds.h"

#include "Api/DelphiClasses/ClassSearcher.h"
#include "Api/DelphiClasses/TNTCItemDataList.h"
#include "Api/DelphiClasses/TEWGraphicButtonWidget.h"
#include "Api/Properties/Logical/String.h"
#include "Utils/GameModalOverlay.h"
#include <Windows.h>
#include <string>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

namespace
{
	ArkWidget* gArkWidgetInstance = nullptr;
	uint32_t gArkMaterialRightClickLastHandledTick = 0;
	constexpr int kArkConfigResourceId = 101;
	constexpr int kMaxConfiguredUpgrade = 15;

	std::string trimAscii(std::string value)
	{
		const char* ws = " \t\r\n";
		const size_t begin = value.find_first_not_of(ws);
		if (begin == std::string::npos)
			return "";
		const size_t end = value.find_last_not_of(ws);
		return value.substr(begin, end - begin + 1);
	}

	bool tryParseSectionSuffixInt(const std::string& section, const std::string& prefix, int& outValue)
	{
		if (section.rfind(prefix, 0) != 0)
			return false;

		const std::string suffix = section.substr(prefix.size());
		if (suffix.empty())
			return false;

		char* endPtr = nullptr;
		const long parsed = std::strtol(suffix.c_str(), &endPtr, 10);
		if (endPtr == suffix.c_str() || *endPtr != '\0')
			return false;

		outValue = static_cast<int>(parsed);
		return true;
	}

	static bool isNativeItemInfoRejectedSlotType(int16_t slotType) noexcept
	{
		// Reversed in FUN_00757214 (native item-info handler).
		// Type 0 exits immediately, and 10/18/30 are filtered too.
		return slotType == 0 || slotType == 10 || slotType == 18 || slotType == 30;
	}

	static bool usesSubtypeDrivenMaterialInfoRoute(int16_t slotType) noexcept
	{
		// In FUN_00757214 the route switch uses only the low byte (slot+0xB4),
		// and 0x13 consumes slotSubType (slot+0xB6) as a 1-based selector.
		return static_cast<uint8_t>(slotType & 0x00FF) == 0x13;
	}

	static int16_t getMaterialRouteSubTypeForSlot(int materialSlotIndexZeroBased) noexcept
	{
		return static_cast<int16_t>(materialSlotIndexZeroBased + 1);
	}

	void setDirectChildrenVisible(TLBSWidget* parent, bool visible) noexcept
	{
		if (parent == nullptr)
			return;

		TLBSWidgetList children = parent->getChildren();
		for (uint32_t i = 0; i < children.size(); ++i)
		{
			TLBSWidget* child = children.getItem(static_cast<int>(i));
			if (child != nullptr)
				child->setVisible(visible);
		}
	}

	void collectWidgetsByVtableRecursive(TLBSWidget* root, uint32_t vtable, std::vector<TLBSWidget*>& out) noexcept
	{
		if (root == nullptr)
			return;

		if (root->getVTable() == vtable)
			out.push_back(root);

		TLBSWidgetList children = root->getChildren();
		for (uint32_t i = 0; i < children.size(); ++i)
		{
			TLBSWidget* child = children.getItem(static_cast<int>(i));
			if (child != nullptr)
				collectWidgetsByVtableRecursive(child, vtable, out);
		}
	}

	void copyIconVisualStyle(TNTIconWidget* dst, TNTIconWidget* src) noexcept
	{
		if (dst == nullptr || src == nullptr)
			return;

		// Copy TEWControlWidget image setup (sheet + views pointer) from native widget.
		dst->setImageData(src->getImageData());

		// Mirror visual flags used by native icon widgets (without touching callbacks/item payload).
		auto* d = reinterpret_cast<uint8_t*>(dst);
		auto* s = reinterpret_cast<uint8_t*>(src);
		// widgetBgra (0x41) intentionally not copied — inventory slots carry a dark tint
		// that would bleed onto our upgrade widget slots.
		d[0x78] = s[0x78]; // showEdgesInblue
		d[0x8C] = s[0x8C]; // keepTransparency
		d[0x8D] = s[0x8D]; // resized
		d[0xA8] = s[0xA8]; // imageIf
		d[0xA9] = s[0xA9]; // edge/filter flags
		d[0xAA] = s[0xAA];
		d[0xAB] = s[0xAB];
	}

	int clampInt(int value, int minValue, int maxValue)
	{
		if (value < minValue)
			return minValue;
		if (value > maxValue)
			return maxValue;
		return value;
	}

	int16_t clampVnum(int value)
	{
		return static_cast<int16_t>(clampInt(value, 0, 0x7FFF));
	}

	HMODULE getCurrentModuleHandle()
	{
		HMODULE module = nullptr;
		if (!GetModuleHandleExA(
			GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCSTR>(&getCurrentModuleHandle),
			&module))
			return nullptr;
		return module;
	}

	bool loadEmbeddedArkConfig(std::string& output)
	{
		__try
		{
			HMODULE module = getCurrentModuleHandle();
			if (module == nullptr)
				return false;

			HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(kArkConfigResourceId), RT_RCDATA);
			if (resource == nullptr)
				return false;

			const DWORD size = SizeofResource(module, resource);
			if (size == 0 || size > 1024 * 1024)
				return false;

			HGLOBAL loaded = LoadResource(module, resource);
			if (loaded == nullptr)
				return false;

			const void* data = LockResource(loaded);
			if (data == nullptr)
				return false;

			output.assign(reinterpret_cast<const char*>(data), reinterpret_cast<const char*>(data) + size);
			return true;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			return false;
		}
	}

	bool readTextFileUtf8OrAnsi(const std::string& path, std::string& output)
	{
		output.clear();
		std::ifstream file(path, std::ios::binary);
		if (!file.is_open())
			return false;

		file.seekg(0, std::ios::end);
		const std::streamoff size = file.tellg();
		if (size <= 0 || size > static_cast<std::streamoff>(1024 * 1024))
			return false;
		file.seekg(0, std::ios::beg);

		output.resize(static_cast<size_t>(size));
		file.read(&output[0], size);
		if (!file.good() && !file.eof())
			return false;

		// Strip UTF-8 BOM if present.
		if (output.size() >= 3 &&
			static_cast<unsigned char>(output[0]) == 0xEF &&
			static_cast<unsigned char>(output[1]) == 0xBB &&
			static_cast<unsigned char>(output[2]) == 0xBF)
		{
			output.erase(0, 3);
		}
		return true;
	}

	bool loadExternalArkConfig(std::string& output, std::string* sourcePath = nullptr)
	{
		char modulePath[MAX_PATH] = {};
		const HMODULE module = getCurrentModuleHandle();
		if (module == nullptr || GetModuleFileNameA(module, modulePath, MAX_PATH) == 0)
			return false;

		// Resolve module directory.
		char* slash = std::strrchr(modulePath, '\\');
		if (slash != nullptr)
			*(slash + 1) = '\0';

		std::vector<std::string> candidates;
		candidates.emplace_back(std::string(modulePath) + "ArkWidgetUpgradeConfig.ini");

		char cwd[MAX_PATH] = {};
		if (GetCurrentDirectoryA(MAX_PATH, cwd) != 0)
		{
			candidates.emplace_back(std::string(cwd) + "\\ArkWidgetUpgradeConfig.ini");
			candidates.emplace_back(std::string(cwd) + "\\ClientModding\\ArkWidgetUpgradeConfig.ini");
		}

		for (const auto& candidate : candidates)
		{
			if (!readTextFileUtf8OrAnsi(candidate, output))
				continue;
			if (sourcePath != nullptr)
				*sourcePath = candidate;
			return true;
		}
		return false;
	}

	using IniValues = std::unordered_map<std::string, std::unordered_map<std::string, int>>;

	bool parseArkConfigText(const std::string& text, IniValues& outValues)
	{
		outValues.clear();
		std::istringstream stream(text);
		std::string line;
		std::string section = "default";

		while (std::getline(stream, line))
		{
			if (!line.empty() && line.back() == '\r')
				line.pop_back();

			line = trimAscii(line);
			if (line.empty() || line[0] == ';' || line[0] == '#')
				continue;

			if (line.front() == '[' && line.back() == ']')
			{
				section = trimAscii(line.substr(1, line.size() - 2));
				continue;
			}

			const size_t eq = line.find('=');
			if (eq == std::string::npos)
				continue;

			std::string key = trimAscii(line.substr(0, eq));
			std::string valueStr = trimAscii(line.substr(eq + 1));
			const size_t commentPos = valueStr.find(';');
			if (commentPos != std::string::npos)
				valueStr = trimAscii(valueStr.substr(0, commentPos));

			if (key.empty() || valueStr.empty())
				continue;

			char* endPtr = nullptr;
			const long parsed = std::strtol(valueStr.c_str(), &endPtr, 10);
			if (endPtr == valueStr.c_str() || *endPtr != '\0')
				continue;

			outValues[section][key] = static_cast<int>(parsed);
		}

		return !outValues.empty();
	}

	bool tryGetIniInt(const IniValues& values, const char* section, const char* key, int& outValue)
	{
		const auto itSection = values.find(section);
		if (itSection == values.end())
			return false;
		const auto itKey = itSection->second.find(key);
		if (itKey == itSection->second.end())
			return false;
		outValue = itKey->second;
		return true;
	}

	std::wstring formatRateLine(const wchar_t* label, int perMille)
	{
		wchar_t buffer[64] = { 0 };
		if (perMille % 10 == 0)
			swprintf(buffer, 64, L"%ls : %d%%", label, perMille / 10);
		else
			swprintf(buffer, 64, L"%ls : %.1f%%", label, static_cast<double>(perMille) / 10.0);
		return std::wstring(buffer);
	}

	// --- Item data lookup used by material icon hover/right-click ---
	// Reversed paths (v3248):
	// 1) Primary in-game lookup used by UI item widgets:
	//    global 0x00788A34 -> [global] as list object, call 0x004D2714(vnum)
	// 2) e_info parser path:
	//    global 0x00787A34 -> [global] as list object, call 0x004D26E8(vnum)
	// Both return ItemDataProperties* (or 0x00782890 sentinel when missing).
	static constexpr uintptr_t kFnLookupItemDataByVnumPrimary = 0x004D2714;
	static constexpr uintptr_t kItemDBGlobalAddrPrimary = 0x00788A34;
	static constexpr uintptr_t kFnLookupItemDataByVnumEInfo = 0x004D26E8;
	static constexpr uintptr_t kItemDBGlobalAddrEInfo = 0x00787A34;
	static constexpr uintptr_t kProtoNotFoundSentinel = 0x00782890;

	struct ProtoMetadataScore
	{
		int score{ 0 };
		uint8_t flag3c{ 0 };
		uint8_t flag50{ 0 };
		uint8_t flag51{ 0 };
		uint8_t flag54{ 0 };
		uint8_t flag55{ 0 };
		int16_t type5e{ 0 };
		int16_t type60{ 0 };
		int16_t type66{ 0 };
		bool hasName{ false };
	};

	static ProtoMetadataScore readProtoMetadataScore(void* proto) noexcept
	{
		ProtoMetadataScore out{};
		if (proto == nullptr || IsBadReadPtr(proto, 0x68))
			return out;

		const auto* p = reinterpret_cast<const uint8_t*>(proto);
		const char* name = *reinterpret_cast<const char* const*>(p + 0x38);
		if (name != nullptr && !IsBadStringPtrA(name, 256))
		{
			out.hasName = true;
			out.score += 1;
		}

		out.flag3c = p[0x3C];
		out.flag50 = p[0x50];
		out.flag51 = p[0x51];
		out.flag54 = p[0x54];
		out.flag55 = p[0x55];
		out.type5e = *reinterpret_cast<const int16_t*>(p + 0x5E);
		out.type60 = *reinterpret_cast<const int16_t*>(p + 0x60);
		out.type66 = *reinterpret_cast<const int16_t*>(p + 0x66);

		if (out.flag3c != 0) out.score += 2;
		if (out.flag50 != 0) out.score += 2;
		if (out.flag51 != 0) out.score += 2;
		if (out.flag54 != 0) out.score += 1;
		if (out.flag55 != 0) out.score += 1;
		if (out.type5e != 0) out.score += 1;
		if (out.type60 != 0) out.score += 1;
		if (out.type66 != 0) out.score += 1;
		return out;
	}

	static __declspec(noinline) void* __cdecl callLookupItemDataByVnumRaw(uintptr_t fn, uintptr_t listObj, int32_t vnum) noexcept
	{
		void* fnAddr = reinterpret_cast<void*>(fn);
		void* result = nullptr;
		__asm
		{
			mov ecx, fnAddr
			mov eax, listObj
			mov edx, vnum
			call ecx
			mov result, eax
		}
		return result;
	}

	static void* tryLookupItemProtoFromGlobal(uintptr_t globalAddr, uintptr_t fn, int32_t vnum, uintptr_t* outGlobalP1, uintptr_t* outListObj) noexcept
	{
		if (outGlobalP1 != nullptr)
			*outGlobalP1 = 0;
		if (outListObj != nullptr)
			*outListObj = 0;

		const uintptr_t p1 = *reinterpret_cast<const uintptr_t*>(globalAddr);
		if (outGlobalP1 != nullptr)
			*outGlobalP1 = p1;
		if (p1 == 0)
			return nullptr;

		const uintptr_t listObj = *reinterpret_cast<const uintptr_t*>(p1);
		if (outListObj != nullptr)
			*outListObj = listObj;
		if (listObj == 0)
			return nullptr;

		void* proto = callLookupItemDataByVnumRaw(fn, listObj, vnum);
		if (proto == reinterpret_cast<void*>(kProtoNotFoundSentinel))
			proto = nullptr;
		return proto;
	}

	static void* lookupItemProto(int16_t vnum, int* outSource = nullptr, uintptr_t* outGlobalP1 = nullptr, uintptr_t* outListObj = nullptr) noexcept
	{
		if (outGlobalP1 != nullptr)
			*outGlobalP1 = 0;
		if (outListObj != nullptr)
			*outListObj = 0;
		if (outSource != nullptr)
			*outSource = 0;
		__try
		{
			// Source 1: resolved singleton list object (no hardcoded global deref).
			TNTCItemDataList* singletonList = TNTCItemDataList::getNtInstance();
			if (singletonList != nullptr && !IsBadReadPtr(singletonList, sizeof(TNTCItemDataList)))
			{
				void* proto = callLookupItemDataByVnumRaw(
					kFnLookupItemDataByVnumPrimary,
					reinterpret_cast<uintptr_t>(singletonList),
					static_cast<int32_t>(vnum));
				if (proto == reinterpret_cast<void*>(kProtoNotFoundSentinel))
					proto = nullptr;
				if (proto != nullptr)
				{
					if (outSource != nullptr)
						*outSource = 1;
					if (outListObj != nullptr)
						*outListObj = reinterpret_cast<uintptr_t>(singletonList);
					return proto;
				}
			}

			// Source 2: primary native lookup used by widget flows.
			uintptr_t p1 = 0;
			uintptr_t listObj = 0;
			void* proto = tryLookupItemProtoFromGlobal(
				kItemDBGlobalAddrPrimary,
				kFnLookupItemDataByVnumPrimary,
				static_cast<int32_t>(vnum),
				&p1,
				&listObj);
			if (proto != nullptr)
			{
				if (outGlobalP1 != nullptr)
					*outGlobalP1 = p1;
				if (outListObj != nullptr)
					*outListObj = listObj;
				if (outSource != nullptr)
					*outSource = 2;
				return proto;
			}

			// Source 3: e_info parser lookup path.
			p1 = 0;
			listObj = 0;
			proto = tryLookupItemProtoFromGlobal(
				kItemDBGlobalAddrEInfo,
				kFnLookupItemDataByVnumEInfo,
				static_cast<int32_t>(vnum),
				&p1,
				&listObj);
			if (proto != nullptr)
			{
				if (outGlobalP1 != nullptr)
					*outGlobalP1 = p1;
				if (outListObj != nullptr)
					*outListObj = listObj;
				if (outSource != nullptr)
					*outSource = 3;
				return proto;
			}
			return nullptr;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			if (outSource != nullptr)
				*outSource = 0;
			return nullptr;
		}
	}

	void __fastcall onArkWidgetCloseClicked()
	{
		if (gArkWidgetInstance != nullptr)
			gArkWidgetInstance->Hide();
	}

	void __fastcall onArkWidgetReinforceClicked()
	{
		if (gArkWidgetInstance != nullptr)
			gArkWidgetInstance->Reinforce();
	}

}

bool ArkWidget::Initialize(TLBSWidget* Parent, PacketManager* packetMng)
{
	if (initialized)
		return true;
	if (Parent == nullptr)
		return false;

	rootParent = Parent;
	this->packetMng = packetMng;
	gArkWidgetInstance = this;
	loadUpgradeProfiles();

	initialized = createUpgradeWidget();
	return initialized;
}

void ArkWidget::Show(ArkWidgetType type)
{
	if (!initialized || upgradeWidget == nullptr || !isValidType(type))
		return;

	currentType = type;
	loadUpgradeProfiles();
	currentReq = getStaticRequirements(type);
	currentEquipmentUpgrade = 0;
	applyUpgradeProfile(currentEquipmentUpgrade);
	materialsApplied = false;

	if (modalInputBlocker != nullptr)
	{
		if (rootParent != nullptr)
			modalInputBlocker->setWidgetSize(
				static_cast<int16_t>(rootParent->getWidth()),
				static_cast<int16_t>(rootParent->getHeight()));
		modalInputBlocker->setVisible(true);
	}

	showGameModalOverlay();

	if (rootParent != nullptr)
	{
		rootParent->removeWidget(upgradeWidget);
		rootParent->addWidget(upgradeWidget);
	}
	upgradeWidget->setVisible(true);
	setDirectChildrenVisible(upgradeWidget, true);
	if (reinforceLabel != nullptr)
		reinforceLabel->setVisible(true); // grandchild — must be shown explicitly
	applyCurrentTypeLayout();
	refreshActionButtonLabel();
	refreshTitle();

	// Open with an empty state.
	clearMainSlotIcons();
	clearMaterialLabels();
	materialRightClickWasDown = false;
	materialRightClickLastHandledTick = 0;
	materialNativeInfoRoutingBootstrapped = false;
	materialNativeInfoSlotType = 0;
	materialNativeInfoSlotSubType = 0;
	materialNativeInfoGridBehavior = 0;

	showInventory();
	applyNativeSlotVisualStyleFromInventory();
	configureEquipmentDropSlot();
	observeEquipmentSlotIconChange("show");
	centerWidgets();
}

void ArkWidget::Hide()
{
	hideGameModalOverlay();
	hideInventory();
	previousEquipmentSlotIcon = nullptr;
	hasObservedEquipmentSlotIcon = false;
	materialsApplied = false;
	draggedInventoryType = -1;
	materialRightClickWasDown = false;
	materialRightClickLastHandledTick = 0;
	materialNativeInfoRoutingBootstrapped = false;
	materialNativeInfoSlotType = 0;
	materialNativeInfoSlotSubType = 0;
	materialNativeInfoGridBehavior = 0;

	if (modalInputBlocker != nullptr)
		modalInputBlocker->setVisible(false);

	if (upgradeWidget != nullptr)
	{
		clearMainSlotIcons();
		setDirectChildrenVisible(upgradeWidget, false);
		if (reinforceLabel != nullptr)
			reinforceLabel->setVisible(false); // grandchild — must be hidden explicitly
		upgradeWidget->setVisible(false);
	}
	invalidateMaterialIconCache();
}

bool ArkWidget::IsVisible() const
{
	return upgradeWidget != nullptr && upgradeWidget->isVisible();
}

void ArkWidget::SetRequirements(const UpgradeRequirements& req)
{
	currentReq = req;
	updateDisplay();
}

void ArkWidget::Reinforce()
{
	observeEquipmentSlotIconChange("reinforce-click");

	if (packetMng == nullptr)
		return;
	if (cachedMainSlotCount < 1 || cachedMainSlots[0] == nullptr)
		return;
	if (cachedMainSlots[0]->getIconProperties() == nullptr)
		return;

	const int slotIndex = static_cast<int>(getTopDragEqInfoSourceSlot());
	const int inventoryType = static_cast<int>(draggedInventoryType);
	if (slotIndex < 0 || inventoryType < 0)
		return;

	std::string packet = "ark_up ";
	packet += std::to_string(GetWindowTypeValue(currentType));
	packet += " ";
	packet += std::to_string(slotIndex);
	packet += " ";
	packet += std::to_string(inventoryType);
	packetMng->Send(packet);
}

void ArkWidget::clearMainSlotIcons()
{
	for (int i = 0; i < cachedMainSlotCount; ++i)
	{
		if (cachedMainSlots[i] != nullptr)
			cachedMainSlots[i]->setIconProperties(nullptr);
	}
}

void ArkWidget::clearMaterialSlotIcons()
{
	for (int i = 0; i < kMaxMaterialSlotCount; ++i)
	{
		const int slotIdx = i + 1;
		if (slotIdx < cachedMainSlotCount && cachedMainSlots[slotIdx] != nullptr)
			cachedMainSlots[slotIdx]->setIconProperties(nullptr);
	}
}

void ArkWidget::clearMaterialLabels()
{
	for (int i = 0; i < kMaxMaterialSlotCount; ++i)
	{
		if (materialLabels[i] != nullptr)
			materialLabels[i]->setText((new WString(L""))->get());
	}
}

bool ArkWidget::applyMaterialIconAtIndex(int index, const char* phase, bool setOnSlot, bool verboseLog)
{
	if (index < 0 || index >= kMaxMaterialSlotCount)
		return false;

	const int slotIdx = index + 1;
	if (slotIdx >= cachedMainSlotCount || cachedMainSlots[slotIdx] == nullptr)
		return false;

	const int16_t vnum = materialData[index].vnum;
	if (vnum == 0)
		return false;

	// Look up the display imageId for this vnum from the embedded Item.dat data.
	// imageId != vnum in most cases (e.g. vnum 2809 -> imageId 2738).
	const int16_t imageId = ItemData::GetImageId(vnum);
	const int16_t displayId = (imageId != 0) ? imageId : vnum; // fallback: use vnum if not in table

	auto* icon = new IconProperties();
	std::memset(icon, 0, sizeof(IconProperties));
	icon->setImageId(displayId);
	// Reversed in FUN_00757214:
	// icon type 3 routes through eqinfo switch (FUN_007285E0), where slotType 0x13 is a no-op.
	// Bottom material slots use slotType 0x13 route, so keep icon type non-3.
	icon->setType(1);
	*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(icon) + 0x0E) = -1;
	*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(icon) + 0x20) = -1;

	// Populate proto pointer (icon+0x08) so VMT[1] right-click e_info works.
	int protoSource = 0;
	uintptr_t lookupGlobalP1 = 0;
	uintptr_t lookupListObj = 0;
	void* proto = lookupItemProto(vnum, &protoSource, &lookupGlobalP1, &lookupListObj);
	if (proto != nullptr)
		*reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(icon) + 0x08) = proto;
	(void)verboseLog;
	(void)protoSource;
	(void)lookupGlobalP1;
	(void)lookupListObj;

	cachedMaterialIcons[index] = icon;

	if (setOnSlot)
	{
		cachedMainSlots[slotIdx]->setIconProperties(cachedMaterialIcons[index]);
		cachedMainSlots[slotIdx]->setHandlingClick(true);
	}
	return true;
}

bool ArkWidget::bootstrapMaterialSlotNativeInfoRouting() noexcept
{
	if (materialNativeInfoRoutingBootstrapped)
		return !isNativeItemInfoRejectedSlotType(materialNativeInfoSlotType);

	materialNativeInfoRoutingBootstrapped = true;
	materialNativeInfoSlotType = 0;
	materialNativeInfoSlotSubType = 0;
	materialNativeInfoGridBehavior = 0;

	if (rootParent == nullptr)
		return false;

	static const uint32_t dragVtable = static_cast<uint32_t>(
		ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable());
	if (dragVtable == 0)
		return false;

	auto adoptFromDragSlots = [&](const std::vector<TLBSWidget*>& dragSlots, bool preferBottom) -> bool
	{
		TNTDragIconWidget* best = nullptr;
		int bestY = preferBottom ? -0x7FFFFFFF : 0x7FFFFFFF;

		for (TLBSWidget* w : dragSlots)
		{
			if (w == nullptr || w->getVTable() != dragVtable)
				continue;

			auto* slot = reinterpret_cast<TNTDragIconWidget*>(w);
			const int16_t slotType = slot->getSlotType();
			if (isNativeItemInfoRejectedSlotType(slotType))
				continue;

			const Border b = slot->getBorder();
			const int y = b.topLeftY;
			if (best == nullptr ||
				(preferBottom ? (y > bestY) : (y < bestY)))
			{
				best = slot;
				bestY = y;
			}
		}

		if (best == nullptr)
			return false;

		materialNativeInfoSlotType = best->getSlotType();
		materialNativeInfoSlotSubType = best->getSlotSubType();
		materialNativeInfoGridBehavior = best->getGridBehavior();
		return true;
	};

	// 1) Prefer copying from native TNTItemUpgradeWidget material slots (same UI flow).
	auto nativeUpgradeWidgets = rootParent->findClasses(std::string("TNTItemUpgradeWidget"));
	for (TLBSWidget* nativeUpgrade : nativeUpgradeWidgets)
	{
		if (nativeUpgrade == nullptr)
			continue;

		std::vector<TLBSWidget*> dragSlots;
		collectWidgetsByVtableRecursive(nativeUpgrade, dragVtable, dragSlots);
		if (adoptFromDragSlots(dragSlots, true))
			break;
	}

	// 2) Fallback: inventory drag slots (still native-routed values, no hardcoded type).
	if (isNativeItemInfoRejectedSlotType(materialNativeInfoSlotType))
	{
		TLBSWidget* inventoryRoot = inventoryWidget;
		if (inventoryRoot == nullptr)
		{
			auto invWidgets = rootParent->findClasses(std::string("TNTCharacterInventoryInfoWidget"));
			if (!invWidgets.empty())
				inventoryRoot = invWidgets.front();
		}

		if (inventoryRoot != nullptr)
		{
			std::vector<TLBSWidget*> dragSlots;
			collectWidgetsByVtableRecursive(inventoryRoot, dragVtable, dragSlots);
			(void)adoptFromDragSlots(dragSlots, false);
		}
	}

	// 3) Last fallback: clone routing from our own top equipment drag slot.
	// It is already configured to a native-accepted route in configureEquipmentDropSlot().
	if (isNativeItemInfoRejectedSlotType(materialNativeInfoSlotType))
	{
		if (cachedMainSlotCount > 0 && cachedMainSlots[0] != nullptr &&
			cachedMainSlots[0]->getVTable() == dragVtable)
		{
			auto* topSlot = reinterpret_cast<TNTDragIconWidget*>(cachedMainSlots[0]);
			const int16_t topType = topSlot->getSlotType();
			if (!isNativeItemInfoRejectedSlotType(topType))
			{
				materialNativeInfoSlotType = topType;
				materialNativeInfoSlotSubType = topSlot->getSlotSubType();
				materialNativeInfoGridBehavior = topSlot->getGridBehavior();
			}
		}
	}

	if (isNativeItemInfoRejectedSlotType(materialNativeInfoSlotType))
		return false;

	const int materialSlotCount = getMaterialSlotCountForType(currentType);
	for (int i = 0; i < materialSlotCount; ++i)
	{
		const int slotIdx = i + 1;
		if (slotIdx >= cachedMainSlotCount || cachedMainSlots[slotIdx] == nullptr)
			continue;
		if (cachedMainSlots[slotIdx]->getVTable() != dragVtable)
			continue;

		auto* slot = reinterpret_cast<TNTDragIconWidget*>(cachedMainSlots[slotIdx]);
		slot->setSlotType(materialNativeInfoSlotType);
		int16_t slotSubType = materialNativeInfoSlotSubType;
		if (usesSubtypeDrivenMaterialInfoRoute(materialNativeInfoSlotType) && slotSubType <= 0)
			slotSubType = getMaterialRouteSubTypeForSlot(i);
		slot->setSlotSubType(slotSubType);
		slot->setGridBehavior(materialNativeInfoGridBehavior);
		slot->setHandlingClick(true);
		slot->setAcceptDrop(false);
		slot->setDragEnabled(false);
		// Keep D2 off by default to suppress autonomous native dispatch.
		// We enable it only for the exact manual call in tickMaterialSlotRightClick().
		*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(slot) + 0xD2) = 0;
		// Do NOT set byte 0xD3=1 here: that is the "native active flag" that makes the
		// game's own event dispatcher call VMT[1] on right-click. The tick already calls
		// VMT[1] manually through DraggableSlot::dispatchNativeDragSlotMouseEvent(), so
		// setting 0xD3 would cause a second, duplicate tooltip display.
		*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(slot) + 0xD3) = 0;
	}

	return true;
}

bool ArkWidget::syncMaterialSlotRoutingFromInventoryMatch(TNTDragIconWidget* slot, IconProperties* icon) noexcept
{
	if (slot == nullptr || icon == nullptr || rootParent == nullptr)
		return false;

	const uintptr_t targetProto = *reinterpret_cast<const uintptr_t*>(
		reinterpret_cast<const uint8_t*>(icon) + 0x08);
	const int16_t targetImageId = *reinterpret_cast<const int16_t*>(
		reinterpret_cast<const uint8_t*>(icon) + 0x0C);

	TLBSWidget* inventoryRoot = inventoryWidget;
	if (inventoryRoot == nullptr)
	{
		auto invWidgets = rootParent->findClasses(std::string("TNTCharacterInventoryInfoWidget"));
		if (!invWidgets.empty())
			inventoryRoot = invWidgets.front();
	}
	if (inventoryRoot == nullptr)
		return false;

	static const uint32_t dragVtable = static_cast<uint32_t>(
		ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable());
	if (dragVtable == 0)
		return false;

	std::vector<TLBSWidget*> dragSlots;
	collectWidgetsByVtableRecursive(inventoryRoot, dragVtable, dragSlots);

	TNTDragIconWidget* protoMatch = nullptr;
	TNTDragIconWidget* imageMatch = nullptr;

	for (TLBSWidget* w : dragSlots)
	{
		if (w == nullptr || w->getVTable() != dragVtable)
			continue;

		auto* invSlot = reinterpret_cast<TNTDragIconWidget*>(w);
		IconProperties* invIcon = invSlot->getIconProperties();
		if (invIcon == nullptr)
			continue;

		const uintptr_t invProto = *reinterpret_cast<const uintptr_t*>(
			reinterpret_cast<const uint8_t*>(invIcon) + 0x08);
		if (targetProto != 0 && invProto == targetProto)
		{
			protoMatch = invSlot;
			break;
		}

		const int16_t invImageId = *reinterpret_cast<const int16_t*>(
			reinterpret_cast<const uint8_t*>(invIcon) + 0x0C);
		if (imageMatch == nullptr && targetImageId != 0 && invImageId == targetImageId)
			imageMatch = invSlot;
	}

	TNTDragIconWidget* src = (protoMatch != nullptr) ? protoMatch : imageMatch;
	if (src == nullptr)
		return false;

	slot->setSlotType(src->getSlotType());
	slot->setSlotSubType(src->getSlotSubType());
	slot->setSlotIndex(src->getSlotIndex());
	slot->setGridBehavior(src->getGridBehavior());
	slot->setHandlingClick(true);
	slot->setAcceptDrop(false);
	slot->setDragEnabled(false);
	*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(slot) + 0xD2) = 0;
	// Do NOT set byte 0xD3=1: see bootstrapMaterialSlotNativeInfoRouting for reasoning.
	*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(slot) + 0xD3) = 0;
	return true;
}

void ArkWidget::tickMaterialSlotRightClick() noexcept
{
	uint32_t nowMs = 0;
	if (!beginRightClickPress(
		materialRightClickWasDown,
		materialRightClickLastHandledTick,
		180u,
		&gArkMaterialRightClickLastHandledTick,
		220u,
		&nowMs))
	{
		return;
	}

	if (upgradeWidget == nullptr || !upgradeWidget->isVisible())
		return;

	(void)bootstrapMaterialSlotNativeInfoRouting();

	const int materialSlotCount = getMaterialSlotCountForType(currentType);
	for (int i = 0; i < materialSlotCount; ++i)
	{
		const int slotIdx = i + 1;
		if (slotIdx >= cachedMainSlotCount || cachedMainSlots[slotIdx] == nullptr)
			continue;

		auto* slot = cachedMainSlots[slotIdx];
		if (slot->getIconProperties() == nullptr)
			continue;

		if (slot->getVTable() != static_cast<uint32_t>(
			ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable()))
			continue;

		int16_t localX = 0;
		int16_t localY = 0;
		if (!tryGetSlotLocalCursorPos(upgradeWidget, slot, localX, localY))
			continue;

		// Route through the native drag-slot handler (VMT[1]) so item info
		// is opened by the game exactly like TNTItemUpgradeWidget.
		auto* dragSlot = reinterpret_cast<TNTDragIconWidget*>(slot);
		IconProperties* icon = dragSlot->getIconProperties();
		(void)syncMaterialSlotRoutingFromInventoryMatch(dragSlot, icon);

		const int16_t beforeType = dragSlot->getSlotType();
		if (isNativeItemInfoRejectedSlotType(beforeType) &&
			!isNativeItemInfoRejectedSlotType(materialNativeInfoSlotType))
		{
			dragSlot->setSlotType(materialNativeInfoSlotType);
			dragSlot->setSlotSubType(materialNativeInfoSlotSubType);
			dragSlot->setGridBehavior(materialNativeInfoGridBehavior);
		}

		if (usesSubtypeDrivenMaterialInfoRoute(dragSlot->getSlotType()))
		{
			const int16_t wantedSubType = getMaterialRouteSubTypeForSlot(i);
			if (dragSlot->getSlotSubType() <= 0)
				dragSlot->setSlotSubType(wantedSubType);
			*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(dragSlot) + 0xD3) = 0;

			// Reversed: icon type 3 enters eqinfo branch where slotType 0x13 does nothing.
			// Keep material slot icons in the native non-3 path.
			if (icon != nullptr)
			{
				auto* iconRaw = reinterpret_cast<uint8_t*>(icon);
				if (iconRaw[0x10] == 3)
					iconRaw[0x10] = 1;
			}
		}

		const bool called = dispatchNativeDragSlotMouseEvent(
			dragSlot,
			0x10,
			localX,
			localY,
			true);
		if (called)
		{
			materialRightClickLastHandledTick = nowMs;
			gArkMaterialRightClickLastHandledTick = nowMs;
		}
		break;
	}
}

void ArkWidget::Tick()
{
	if (!initialized || upgradeWidget == nullptr || !upgradeWidget->isVisible())
		return;

	observeEquipmentSlotIconChange("tick");
	tickTopDragSlotEqInfoRightClick();
	tickMaterialSlotRightClick();
}

void ArkWidget::SetMainSlotItem(int slotIndex, int16_t vnum, int8_t upgrade, int8_t rarity)
{
	if (slotIndex < 0 || slotIndex >= cachedMainSlotCount)
		return;
	auto* slot = cachedMainSlots[slotIndex];
	if (slot == nullptr)
		return;

	auto* icon = new IconProperties();
	std::memset(icon, 0, sizeof(IconProperties));
	icon->setImageId(vnum);
	*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(icon) + 0x0E) = -1;
	*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(icon) + 0x20) = -1;
	*reinterpret_cast<int8_t*>(reinterpret_cast<uint8_t*>(icon) + 0x1C) = rarity;
	*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(icon) + 0x1E) = upgrade;
	slot->setIconProperties(icon);

	if (slotIndex == 0)
	{
		currentEquipmentUpgrade = static_cast<int>(upgrade);
		setTopDragEqInfoSourceSlot(-1);
		// Apply after icon assignment so vnum/rarity/upgrade selectors can resolve from icon payload.
		applyUpgradeProfile(currentEquipmentUpgrade);
	}
}

void ArkWidget::ClearMainSlot(int slotIndex)
{
	if (slotIndex < 0 || slotIndex >= cachedMainSlotCount)
		return;
	if (slotIndex == 0)
	{
		currentEquipmentUpgrade = 0;
		setTopDragEqInfoSourceSlot(-1);
		applyUpgradeProfile(currentEquipmentUpgrade);
	}
	if (cachedMainSlots[slotIndex] != nullptr)
		cachedMainSlots[slotIndex]->setIconProperties(nullptr);
}

TNTIconWidget* ArkWidget::GetMainSlot(int slotIndex) const
{
	if (slotIndex < 0 || slotIndex >= cachedMainSlotCount)
		return nullptr;
	return cachedMainSlots[slotIndex];
}

void ArkWidget::SetMaterialSlot(int index, int16_t vnum, int baseQuantity)
{
	if (index < 0 || index >= kMaxMaterialSlotCount)
		return;

	materialData[index].vnum = vnum;
	materialData[index].baseQuantity = baseQuantity;
	invalidateMaterialIconCache();

	// If an item is already in the equipment slot, apply the icon immediately
	if (cachedMainSlotCount > 0 && cachedMainSlots[0] != nullptr
		&& cachedMainSlots[0]->getIconProperties() != nullptr
		&& index < getMaterialSlotCountForType(currentType))
	{
		applyMaterialIconAtIndex(index, "set-slot", true, false);
		updateMaterialQuantities();
	}
}

void ArkWidget::SetUpgradeLevel(int level)
{
	currentEquipmentUpgrade = level;
	applyUpgradeProfile(currentEquipmentUpgrade);
	if (cachedMainSlotCount > 0 && cachedMainSlots[0] != nullptr &&
		cachedMainSlots[0]->getIconProperties() != nullptr)
		applyMaterialIcons();
	updateMaterialQuantities();
}

void ArkWidget::applyMaterialIcons()
{
	const int materialSlotCount = getMaterialSlotCountForType(currentType);
	for (int i = 0; i < materialSlotCount; ++i)
	{
		applyMaterialIconAtIndex(i, "apply", true, true);
	}
	materialsApplied = true;
}

void ArkWidget::invalidateMaterialIconCache()
{
	for (int i = 0; i < kMaxMaterialSlotCount; ++i)
	{
		if (cachedMaterialIcons[i] == nullptr)
			continue;

		int slotIdx = i + 1;
		if (slotIdx < cachedMainSlotCount && cachedMainSlots[slotIdx] != nullptr &&
			cachedMainSlots[slotIdx]->getIconProperties() == cachedMaterialIcons[i])
			cachedMainSlots[slotIdx]->setIconProperties(nullptr);
		cachedMaterialIcons[i] = nullptr;
	}
	materialsApplied = false;
}

bool ArkWidget::loadUpgradeProfiles()
{
	IniValues iniValues{};
	std::string rawConfig{};
	std::string configSource{};
	bool hasExternalConfig = false;
	bool hasEmbeddedConfig = false;
	const int windowTypeValue = GetWindowTypeValue(currentType);
	const bool useLegacySections = (currentType == ArkWidgetType::UpgradeEq);
	const std::string typedDefaultSection = "type" + std::to_string(windowTypeValue) + "_default";
	const std::string typedUpgradePrefix = "type" + std::to_string(windowTypeValue) + "_upgrade_";
	const std::string typedRarityPrefix = "type" + std::to_string(windowTypeValue) + "_rarity_";
	const std::string typedVnumPrefix = "type" + std::to_string(windowTypeValue) + "_vnum_";
	constexpr int kMaxEconomyValue = 2000000000;
	constexpr int kMinRatePerMille = 0;
	constexpr int kMaxRatePerMille = 1000;

	if (loadExternalArkConfig(rawConfig, &configSource))
	{
		hasExternalConfig = parseArkConfigText(rawConfig, iniValues);
	}
	if (!hasExternalConfig)
	{
		rawConfig.clear();
		hasEmbeddedConfig = loadEmbeddedArkConfig(rawConfig) && parseArkConfigText(rawConfig, iniValues);
		if (hasEmbeddedConfig)
			configSource = "<embedded-resource>";
	}

	UpgradeProfile fallback = makeBuiltinProfile(currentType);

	struct MaterialKeys
	{
		const char* vnumKey;
		const char* amountKey;
	};

	static constexpr MaterialKeys kMaterialKeys[kMaxMaterialSlotCount] = {
		{ "material1_vnum", "material1_amount" },
		{ "material2_vnum", "material2_amount" },
		{ "material3_vnum", "material3_amount" },
		{ "material4_vnum", "material4_amount" },
		{ "material5_vnum", "material5_amount" },
	};

	auto getIniValueWithFallback = [&](const char* section, const char* key, const char* legacySection, int defaultValue) -> int
		{
			int value = 0;
			if (tryGetIniInt(iniValues, section, key, value))
				return value;
			if (useLegacySections && legacySection != nullptr &&
				tryGetIniInt(iniValues, legacySection, key, value))
				return value;
			return defaultValue;
		};

	auto readProfileSection = [&](const char* section, const char* legacySection, const UpgradeProfile& defaults) -> UpgradeProfile
		{
			UpgradeProfile profile = defaults;
			profile.valid = true;

			profile.req.gold = clampInt(
				getIniValueWithFallback(section, "gold", legacySection, defaults.req.gold),
				0,
				kMaxEconomyValue);
			profile.req.cella = clampInt(
				getIniValueWithFallback(section, "cella", legacySection, defaults.req.cella),
				0,
				kMaxEconomyValue);
			profile.req.gem = clampInt(
				getIniValueWithFallback(section, "gem", legacySection, defaults.req.gem),
				0,
				kMaxEconomyValue);
			profile.req.successRate = clampInt(
				getIniValueWithFallback(section, "success", legacySection, defaults.req.successRate),
				kMinRatePerMille,
				kMaxRatePerMille);
			profile.req.fixedRate = clampInt(
				getIniValueWithFallback(section, "fixed", legacySection, defaults.req.fixedRate),
				kMinRatePerMille,
				kMaxRatePerMille);
			profile.req.failRate = clampInt(
				getIniValueWithFallback(section, "fail", legacySection, defaults.req.failRate),
				kMinRatePerMille,
				kMaxRatePerMille);

			for (int i = 0; i < kMaxMaterialSlotCount; ++i)
			{
				profile.materials[i].vnum = clampVnum(
					getIniValueWithFallback(section, kMaterialKeys[i].vnumKey, legacySection, defaults.materials[i].vnum));
				profile.materials[i].baseQuantity = clampInt(
					getIniValueWithFallback(section, kMaterialKeys[i].amountKey, legacySection, defaults.materials[i].baseQuantity),
					0,
					kMaxEconomyValue);
			}
			return profile;
		};

	defaultProfile = readProfileSection(
		typedDefaultSection.c_str(),
		useLegacySections ? "default" : nullptr,
		fallback);
	hasDefaultProfile = true;

	auto collectProfilesByPrefix = [&](const std::string& typedPrefix, const char* legacyPrefix, std::unordered_map<int, UpgradeProfile>& outMap)
	{
		outMap.clear();
		for (const auto& sectionEntry : iniValues)
		{
			int key = 0;
			if (!tryParseSectionSuffixInt(sectionEntry.first, typedPrefix, key))
				continue;
			outMap[key] = readProfileSection(sectionEntry.first.c_str(), nullptr, defaultProfile);
		}

		if (!useLegacySections || legacyPrefix == nullptr)
			return;

		const std::string legacyPrefixString = legacyPrefix;
		for (const auto& sectionEntry : iniValues)
		{
			int key = 0;
			if (!tryParseSectionSuffixInt(sectionEntry.first, legacyPrefixString, key))
				continue;
			if (outMap.find(key) != outMap.end())
				continue; // typed section overrides legacy one
			outMap[key] = readProfileSection(sectionEntry.first.c_str(), nullptr, defaultProfile);
		}
	};

	collectProfilesByPrefix(typedUpgradePrefix, "upgrade_", upgradeProfiles);
	collectProfilesByPrefix(typedRarityPrefix, "rarity_", rarityProfiles);
	collectProfilesByPrefix(typedVnumPrefix, "vnum_", vnumProfiles);

	return true;
}

void ArkWidget::applyUpgradeProfile(int upgrade)
{
	UpgradeProfile profile = hasDefaultProfile ? defaultProfile : makeBuiltinProfile(currentType);
	int resolvedUpgrade = upgrade;
	int resolvedRarity = 0;
	int resolvedVnum = 0;

	IconProperties* icon = nullptr;
	if (cachedMainSlotCount > 0 && cachedMainSlots[0] != nullptr)
		icon = cachedMainSlots[0]->getIconProperties();
	if (icon != nullptr)
	{
		resolvedUpgrade = readUpgradeFromIcon(icon);
		resolvedRarity = readRarityFromIcon(icon);
		resolvedVnum = readVnumFromIcon(icon);
	}

	// Selector precedence:
	// 1) rarity rule
	// 2) upgrade rule (wins over rarity, requested behavior)
	// 3) vnum rule (most specific exact-item override)
	if (icon != nullptr)
	{
		const auto itRarity = rarityProfiles.find(resolvedRarity);
		if (itRarity != rarityProfiles.end() && itRarity->second.valid)
			profile = itRarity->second;
	}

	const auto itUpgrade = upgradeProfiles.find(resolvedUpgrade);
	if (itUpgrade != upgradeProfiles.end() && itUpgrade->second.valid)
		profile = itUpgrade->second;

	if (icon != nullptr)
	{
		const auto itVnum = vnumProfiles.find(resolvedVnum);
		if (itVnum != vnumProfiles.end() && itVnum->second.valid)
			profile = itVnum->second;
	}

	bool materialChanged = false;
	for (int i = 0; i < kMaxMaterialSlotCount; ++i)
	{
		if (materialData[i].vnum != profile.materials[i].vnum ||
			materialData[i].baseQuantity != profile.materials[i].baseQuantity)
			materialChanged = true;
		materialData[i] = profile.materials[i];
	}
	if (materialChanged)
		invalidateMaterialIconCache();

	currentReq = profile.req;
	if (upgradeWidget != nullptr)
		updateDisplay();

}

int ArkWidget::readRarityFromIcon(const IconProperties* icon)
{
	if (icon == nullptr)
		return 0;

	// Prefer the native wrapper field (+0x22), fallback to legacy slot (+0x1C).
	const auto* raw = reinterpret_cast<const uint8_t*>(icon);
	const int rarity22 = static_cast<int>(static_cast<int8_t>(*(raw + 0x22)));
	if (rarity22 >= -2 && rarity22 <= 20)
		return rarity22;
	return static_cast<int>(static_cast<int8_t>(*(raw + 0x1C)));
}

int ArkWidget::readVnumFromIcon(const IconProperties* icon)
{
	if (icon == nullptr)
		return 0;

	const auto* raw = reinterpret_cast<const uint8_t*>(icon);
	const uintptr_t itemPropAddr = *reinterpret_cast<const uintptr_t*>(raw + 0x08);
	if (itemPropAddr != 0 && !IsBadReadPtr(reinterpret_cast<const void*>(itemPropAddr), sizeof(int32_t)))
	{
		// ItemData list node id at +0x00 is the item vnum.
		const int32_t vnum = *reinterpret_cast<const int32_t*>(itemPropAddr);
		if (vnum > 0 && vnum <= 0x7FFF)
			return static_cast<int>(vnum);
	}

	// Fallback when itemProp is unavailable.
	const int16_t imageId = *reinterpret_cast<const int16_t*>(raw + 0x0C);
	return (imageId > 0) ? static_cast<int>(imageId) : 0;
}

int ArkWidget::readUpgradeFromIcon(const IconProperties* icon)
{
	if (icon == nullptr)
		return 0;

	// Native icon data built by FUN_004ce8b0 writes upgrade as 16-bit at +0x1E.
	// Some client paths still expose an 8-bit view at +0x23 in wrappers.
	// Prefer +0x1E when sane, fallback to +0x23.
	const auto* raw = reinterpret_cast<const uint8_t*>(icon);
	const int up16 = static_cast<int>(*reinterpret_cast<const int16_t*>(raw + 0x1E));
	if (up16 >= 0 && up16 <= kMaxConfiguredUpgrade)
		return up16;
	const int up8 = static_cast<int>(static_cast<int8_t>(*(raw + 0x23)));
	if (up8 >= 0 && up8 <= kMaxConfiguredUpgrade)
		return up8;
	return 0;
}

void ArkWidget::updateMaterialQuantities()
{
	const int materialSlotCount = getMaterialSlotCountForType(currentType);
	for (int i = 0; i < kMaxMaterialSlotCount; ++i)
	{
		if (materialLabels[i] == nullptr || i >= materialSlotCount)
			continue;

		int quantity = materialData[i].baseQuantity;
		const wchar_t* unit = (materialData[i].vnum == 1046) ? L"Gold" : L"Piece";
		wchar_t buf[64];
		swprintf(buf, 64, L"x%d %ls", quantity, unit);
		materialLabels[i]->setText((new WString(buf))->get());
	}
}

void ArkWidget::updateDisplay()
{
	if (upgradeWidget == nullptr)
		return;

	static const wchar_t* kRateLabels[3] = { L"Success", L"Level Fixed", L"Fail" };
	const int rates[3] = { currentReq.successRate, currentReq.fixedRate, currentReq.failRate };
	for (int i = 0; i < 3; ++i)
	{
		if (rateLabels[i] == nullptr)
			continue;
		const std::wstring text = formatRateLine(kRateLabels[i], rates[i]);
		rateLabels[i]->setText((new WString(text.c_str()))->get());
	}

	updateMaterialQuantities();

}

bool ArkWidget::createUpgradeWidget()
{
	if (upgradeWidget != nullptr)
		return true;
	if (rootParent == nullptr)
		return false;

	// --- Modal input blocker ---
	modalInputBlocker = new TEWCustomPanelWidget(
		rootParent,
		Border(0, 0, rootParent->getWidth(), rootParent->getHeight()),
		ImageData(),
		ImagePadding()
	);
	if (modalInputBlocker != nullptr)
	{
		modalInputBlocker->setVisible(false);
		modalInputBlocker->setMovable(false);
		modalInputBlocker->setLockPositionToScreen(true);
		modalInputBlocker->setLockMargin(0);
		modalInputBlocker->setHandlingClick(true);
		modalInputBlocker->setPanelFillColor(Bgra(0, 0, 0, 0));
		modalInputBlocker->setPanelBorderColor(Bgra(0, 0, 0, 0));
		rootParent->addWidget(modalInputBlocker);
	}

	upgradeWidget = new TEWCustomPanelWidget(
		rootParent,
		Border(0, 0, 331, 327),
		ImageData(1593835577, 512, 512, new PictureDisplayer({
			PictureView(59, 59, 40, 15),
			PictureView(1,  1,  58, 58),
			PictureView(59, 1,  40, 58),
			PictureView(99, 1,  14, 58),
			PictureView(99, 59, 14, 15),
			PictureView(99, 74, 14, 48),
			PictureView(59, 74, 40, 48),
			PictureView(1,  74, 58, 48),
			PictureView(1,  59, 58, 15),
		})),
		ImagePadding(58, 331 - 58 - 14, 14, 58, 327 - 58 - 48, 48)
	);
	if (upgradeWidget == nullptr)
		return false;

	upgradeWidget->setMovable(true);
	upgradeWidget->setLockPositionToScreen(true);
	upgradeWidget->setLockMargin(1);
	upgradeWidget->setHandlingClick(true);
	rootParent->addWidget(upgradeWidget);

	static WString kInitTitle(L"");
	captionBar = new TEWCaptionBar(
		upgradeWidget,
		Border(2, 2, 327, 33),
		Bgra(0, 0, 0, 0),
		TextStyle(2),
		TextPosition(8, 7, 300, 21, &kInitTitle, true)
	);
	upgradeWidget->addWidget(captionBar);
	captionBar->setWidgetBgra(Bgra(0, 0, 0, 0));
	captionBar->setVisible(true);

	auto* closeBtn = new TEWGraphicButtonWidget(
		upgradeWidget,
		Border(306, 7, 20, 21),
		Bgra(255, 255, 255, 255),
		ImageData(1593835577, 512, 512, new PictureDisplayer({
			PictureView(279, 1, 20, 21),
			PictureView(301, 1, 20, 21),
			PictureView(323, 1, 20, 21),
		})),
		ImagePadding(0, 0, 0, 0, 0, 0),
		Callback(onArkWidgetCloseClicked, 0),
		2, 3
	);
	upgradeWidget->addWidget(closeBtn);
	closeBtn->setVisible(true);

	auto* centerLabel = new TEWLabel(
		upgradeWidget,
		Border(130, 121, 140, 14),
		TextStyle(1),
		TextPosition(0, 0, 138, 13, new WString(L"Weapons and Equipment"), true)
	);
	upgradeWidget->addWidget(centerLabel);
	centerLabel->setVisible(true);

	transformSymbolLabel = new TEWLabel(
		upgradeWidget,
		Border(154, 140, 21, 21),
		TextStyle(3),
		TextPosition(0, 0, 20, 20, new WString(L"+"), true)
	);
	upgradeWidget->addWidget(transformSymbolLabel);
	transformSymbolLabel->setVisible(true);

	const int16_t kRateY[3] = { 75, 90, 105 };
	static const int16_t kMatX[kMaxMaterialSlotCount] = { 24, 84, 144, 204, 264 };
	for (int i = 0; i < 3; ++i)
	{
		rateLabels[i] = new TEWLabel(
			upgradeWidget,
			Border(190, kRateY[i], 130, 14),
			TextStyle(1),
			TextPosition(0, 0, 128, 13, new WString(L"-"), true)
		);
		upgradeWidget->addWidget(rateLabels[i]);
		rateLabels[i]->setVisible(true);
	}

	auto* equipSlot = createTopDragSlot(upgradeWidget, Border(144, 74, 42, 42));
	if (equipSlot == nullptr)
		return false;

	cachedMainSlots[0] = equipSlot;

	constexpr int16_t kMatY = 181;
	for (int i = 0; i < kMaxMaterialSlotCount; ++i)
	{
		// Native-ctored TNTDragIconWidget: byte 0xD2=1 (set by native ctor) enables
		// VMT[1] right-click e_info handler automatically when icon+0x08 (proto ptr) is set.
		auto* matSlot = createTopDragSlot(upgradeWidget, Border(kMatX[i], kMatY, 42, 42));
		if (matSlot == nullptr)
			return false;
		matSlot->setAcceptDrop(false);
		matSlot->setDragEnabled(false);
		matSlot->setHandlingClick(true);
		// Keep D2 disabled by default. We toggle it on only for the explicit manual
		// call to VMT[1] in tickMaterialSlotRightClick(), which avoids duplicate opens
		// from autonomous native dispatch paths.
		*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(matSlot) + 0xD2) = 0;
		// Keep D3 off for bottom material slots: we route right-click manually in Tick().
		*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(matSlot) + 0xD3) = 0;
		cachedMainSlots[i + 1] = matSlot;
	}
	cachedMainSlotCount = kMaxMaterialSlotCount + 1;
	slotVisualStyleCopied = false;
	configureEquipmentDropSlot();

	constexpr int16_t kQtyY = 225;
	for (int i = 0; i < kMaxMaterialSlotCount; ++i)
	{
		materialLabels[i] = new TEWLabel(
			upgradeWidget,
			Border(kMatX[i], kQtyY, 65, 12),
			TextStyle(1),
			TextPosition(0, 0, 63, 11, new WString(L""), true)
		);
		upgradeWidget->addWidget(materialLabels[i]);
		materialLabels[i]->setVisible(true);
	}

	auto* reinforceBtn = new TEWGraphicButtonWidget(
		upgradeWidget,
		Border(105, 289, 124, 33),
		Bgra(255, 255, 255, 255),
		ImageData(1593835585, 512, 512, new PictureDisplayer({
			PictureView(289, 481, 3, 2),
			PictureView(280, 464, 9, 17),
			PictureView(289, 464, 3, 17),
			PictureView(292, 464, 10, 17),
			PictureView(292, 481, 10, 2),
			PictureView(292, 483, 10, 13),
			PictureView(289, 483, 3, 13),
			PictureView(280, 483, 9, 13),
			PictureView(280, 481, 9, 2),
			PictureView(370, 496, 3, 2),
			PictureView(361, 479, 9, 17),
			PictureView(370, 479, 3, 17),
			PictureView(373, 479, 10, 17),
			PictureView(373, 496, 10, 2),
			PictureView(373, 498, 10, 13),
			PictureView(370, 498, 3, 13),
			PictureView(361, 498, 9, 13),
			PictureView(361, 496, 9, 2),
			PictureView(465, 448, 3, 2),
			PictureView(456, 431, 9, 17),
			PictureView(465, 431, 3, 17),
			PictureView(468, 431, 10, 17),
			PictureView(468, 448, 10, 2),
			PictureView(468, 450, 10, 13),
			PictureView(465, 450, 3, 13),
			PictureView(456, 450, 9, 13),
			PictureView(456, 448, 9, 2),
		})),
		ImagePadding(9, 105, 10, 17, -2, 13),
		Callback(onArkWidgetReinforceClicked, 0),
		5,
		3
	);
	reinforceLabel = new TEWLabel(
		reinforceBtn,
		Border(0, 6, 124, 16),
		TextStyle(
			2,
			TextShadowOrientation::ShadowBottomRight,
			Bgra(255, 255, 255, 255),
			Bgra(0, 0, 0, 255),
			TextAlignment::CenteredCentered),
		TextPosition(1, 1, 122, 14, new WString(L"Upgrade"), true)
	);
	reinforceBtn->addWidget(reinforceLabel);
	reinforceLabel->setWidgetBgra(Bgra(255, 255, 255, 255));
	reinforceLabel->setVisible(true);
	upgradeWidget->addWidget(reinforceBtn);
	reinforceBtn->setVisible(true);
	applyCurrentTypeLayout();
	refreshActionButtonLabel();

	setDirectChildrenVisible(upgradeWidget, false);
	if (reinforceLabel != nullptr)
		reinforceLabel->setVisible(false); // grandchild — not reached by setDirectChildrenVisible
	upgradeWidget->setVisible(false);
	refreshTitle();

	return true;
}

void ArkWidget::showInventory()
{
	if (rootParent == nullptr)
		return;

	auto results = rootParent->findClasses(std::string("TNTCharacterInventoryInfoWidget"));
	if (results.empty())
		return;

	inventoryWidget = results[0];
	inventoryWasAlreadyVisible = inventoryWidget->isVisible();

	inventoryOriginalIndex = rootParent->getChildIndex(inventoryWidget);
	rootParent->removeWidget(inventoryWidget);
	rootParent->addWidget(inventoryWidget);

	inventoryWidget->setVisible(true);
}

void ArkWidget::hideInventory()
{
	if (inventoryWidget == nullptr)
		return;

	if (!inventoryWasAlreadyVisible)
		inventoryWidget->setVisible(false);

	if (inventoryOriginalIndex >= 0 && rootParent != nullptr)
	{
		rootParent->removeWidget(inventoryWidget);
		rootParent->addWidget(inventoryWidget, static_cast<uint32_t>(inventoryOriginalIndex));
	}

	inventoryWidget = nullptr;
	inventoryWasAlreadyVisible = false;
	inventoryOriginalIndex = -1;
}

void ArkWidget::configureEquipmentDropSlot()
{
	if (cachedMainSlots[0] == nullptr)
		return;

	DraggableSlot::SlotSetup slotSetup{};
	slotSetup.slotType = 0xD; // Native TNTItemUpgradeWidget equipment slot type.
	slotSetup.slotSubType = 0;
	slotSetup.slotIndex = 0;
	slotSetup.gridBehavior = 0;
	slotSetup.acceptDrop = true;
	slotSetup.dragEnabled = false;
	slotSetup.setNativeActiveFlag = true;
	slotSetup.enableEqInfoOnRightClick = true;
	slotSetup.eqInfoType = 1;
	slotSetup.eqInfoInitialSourceSlot = -1;
	slotSetup.eqInfoPacketManager = packetMng;
	slotSetup.eqInfoAnchorWidget = upgradeWidget;
	configureTopDragSlot(cachedMainSlots[0], slotSetup);

	// Suppress native VMT[1] eqinfo dispatch (FUN_0073A894 → FUN_00756bb0 → FUN_00727f7c).
	// For slotType 0xD, the native path sends "eqinfo 2 <vnum>" which is wrong for our widget.
	// Our tickTopDragSlotEqInfoRightClick() handles sending "eqinfo 1 <sourceSlot>" instead.
	*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(cachedMainSlots[0]) + 0xD2) = 0;
}

ArkWidget::UpgradeProfile ArkWidget::makeBuiltinProfile(ArkWidgetType type)
{
	UpgradeProfile profile{};
	profile.valid = true;
	profile.req = getStaticRequirements(type);
	if (type == ArkWidgetType::UpgradeEq)
	{
		profile.materials[0] = { 2810, 3 };
		profile.materials[1] = { 2809, 10 };
		profile.materials[2] = { 2004, 100 };
	}
	return profile;
}

const char* ArkWidget::dragSlotLogTag() const noexcept
{
	return "ArkWidget";
}

TNTDragIconWidget* ArkWidget::getTopDragSlotWidget() const noexcept
{
	if (cachedMainSlotCount < 1 || cachedMainSlots[0] == nullptr)
		return nullptr;

	static const uint32_t dragVtable = static_cast<uint32_t>(
		ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable());
	if (cachedMainSlots[0]->getVTable() != dragVtable)
		return nullptr;

	return reinterpret_cast<TNTDragIconWidget*>(cachedMainSlots[0]);
}

void ArkWidget::onTopDragSlotDrop(TNTDragIconWidget* slot, TNTIconWidget* senderWidget, IconProperties* sourceIcon)
{
	if (slot == nullptr || senderWidget == nullptr || sourceIcon == nullptr)
		return;

	// Read inventory type from source drag widget (+0xB6).
	const auto* senderRaw = reinterpret_cast<const uint8_t*>(senderWidget);
	const int16_t inventoryType = *reinterpret_cast<const int16_t*>(senderRaw + 0xB6);

	// Keep strict filtering for upgrade mode.
	if (currentType == ArkWidgetType::UpgradeEq)
	{
		// For UpgradeEq (type 0): only accept items from the Equipment inventory (type 0).
		if (inventoryType != 0)
			return;

		// Read item prototype pointer from IconProperties+0x08.
		// This is the same pointer the native client dereferences as *(int*)(icon+8).
		const auto* iconRaw = reinterpret_cast<const uint8_t*>(sourceIcon);
		const uintptr_t itemPropAddr = *reinterpret_cast<const uintptr_t*>(iconRaw + 0x08);
		// We read up to proto+0x5F (short at +0x5E), so validate 0x60 bytes.
		if (itemPropAddr == 0 || IsBadReadPtr(reinterpret_cast<const void*>(itemPropAddr), 0x60))
			return;

		const auto* ip = reinterpret_cast<const uint8_t*>(itemPropAddr);

		// Filter: only accept main weapon (0), armor (1), secondary weapon (5).
		// Binary-verified offset: *(short*)(proto+0x5E) = equip_type (shifted -2 in v3248).
		const int16_t equipType = *reinterpret_cast<const int16_t*>(ip + 0x5E);
		if (equipType != 0 && equipType != 1 && equipType != 5)
			return;
	}

	// Dismantle mode: accept almost any draggable inventory icon payload.
	auto* newIcon = cloneIconProperties(sourceIcon);
	if (newIcon == nullptr)
		return;

	draggedInventoryType = inventoryType;

	slot->setIconProperties(newIcon);
}

void ArkWidget::onTopDragSlotClickRelease(TNTDragIconWidget* slot, void* sender) noexcept
{
}

void ArkWidget::applyNativeSlotVisualStyleFromInventory()
{
	if (slotVisualStyleCopied)
		return;
	if (inventoryWidget == nullptr)
		return;
	if (cachedMainSlots[0] == nullptr)
		return;

	static const uint32_t dragVtable = static_cast<uint32_t>(
		ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable());
	static const uint32_t coverVtable = static_cast<uint32_t>(
		ClassSearcher::GetClassInfoFromName("TNTCoverIcon").GetVTable());
	static const uint32_t iconVtable = static_cast<uint32_t>(
		ClassSearcher::GetClassInfoFromName("TNTIconWidget").GetVTable());

	std::vector<TLBSWidget*> dragMatches;
	std::vector<TLBSWidget*> coverMatches;
	std::vector<TLBSWidget*> iconMatches;
	collectWidgetsByVtableRecursive(inventoryWidget, dragVtable, dragMatches);
	collectWidgetsByVtableRecursive(inventoryWidget, coverVtable, coverMatches);
	collectWidgetsByVtableRecursive(inventoryWidget, iconVtable, iconMatches);

	TLBSWidget* dragTemplateWidget = nullptr;
	if (!dragMatches.empty())
		dragTemplateWidget = dragMatches.front();
	else if (!coverMatches.empty())
		dragTemplateWidget = coverMatches.front();
	else if (!iconMatches.empty())
		dragTemplateWidget = iconMatches.front();

	if (dragTemplateWidget == nullptr)
		return;

	auto* dragTemplate = reinterpret_cast<TNTIconWidget*>(dragTemplateWidget);
	copyIconVisualStyle(cachedMainSlots[0], dragTemplate);

	for (int i = 1; i < cachedMainSlotCount; ++i)
	{
		if (cachedMainSlots[i] == nullptr)
			continue;
		copyIconVisualStyle(cachedMainSlots[i], dragTemplate);
	}

	// Also mirror native routing fields used by the item-info handler.
	if (dragTemplateWidget->getVTable() == dragVtable)
	{
		auto* dragTemplateSlot = reinterpret_cast<TNTDragIconWidget*>(dragTemplateWidget);
		const int16_t slotType = dragTemplateSlot->getSlotType();
		if (!isNativeItemInfoRejectedSlotType(slotType))
		{
			materialNativeInfoSlotType = slotType;
			materialNativeInfoSlotSubType = dragTemplateSlot->getSlotSubType();
			materialNativeInfoGridBehavior = dragTemplateSlot->getGridBehavior();
			materialNativeInfoRoutingBootstrapped = true;

			for (int i = 1; i < cachedMainSlotCount; ++i)
			{
				if (cachedMainSlots[i] == nullptr || cachedMainSlots[i]->getVTable() != dragVtable)
					continue;
				auto* slot = reinterpret_cast<TNTDragIconWidget*>(cachedMainSlots[i]);
				slot->setSlotType(materialNativeInfoSlotType);
				int16_t slotSubType = materialNativeInfoSlotSubType;
				if (usesSubtypeDrivenMaterialInfoRoute(materialNativeInfoSlotType) && slotSubType <= 0)
					slotSubType = getMaterialRouteSubTypeForSlot(i - 1);
				slot->setSlotSubType(slotSubType);
				slot->setGridBehavior(materialNativeInfoGridBehavior);
			}
		}
	}

	slotVisualStyleCopied = true;
}

void ArkWidget::centerWidgets()
{
	if (rootParent == nullptr || upgradeWidget == nullptr)
		return;

	const int screenW = rootParent->getWidth();
	const int screenH = rootParent->getHeight();
	const int widgetW = upgradeWidget->getWidth();
	const int widgetH = upgradeWidget->getHeight();
	constexpr int gap = 10;

	if (inventoryWidget != nullptr)
	{
		const int invW = inventoryWidget->getWidth();
		const int invH = inventoryWidget->getHeight();
		const int totalW = widgetW + gap + invW;

		const int widgetX = (screenW - totalW) / 2;
		const int invX = widgetX + widgetW + gap;
		const int widgetY = (screenH - widgetH) / 2;
		const int invY = (screenH - invH) / 2;

		upgradeWidget->setWidgetPosition(static_cast<int16_t>(widgetX), static_cast<int16_t>(widgetY));
		inventoryWidget->setWidgetPosition(static_cast<int16_t>(invX), static_cast<int16_t>(invY));
	}
	else
	{
		const int widgetX = (screenW - widgetW) / 2;
		const int widgetY = (screenH - widgetH) / 2;
		upgradeWidget->setWidgetPosition(static_cast<int16_t>(widgetX), static_cast<int16_t>(widgetY));
	}
}

void ArkWidget::refreshTitle()
{
	if (upgradeWidget == nullptr || captionBar == nullptr)
		return;

	wchar_t* title = getTitleForType(currentType);
	if (title != nullptr)
		captionBar->setText(title);
}

void ArkWidget::refreshActionButtonLabel()
{
	if (reinforceLabel == nullptr)
		return;

	static WString kUpgradeLabel(L"Upgrade");
	static WString kDismantleLabel(L"Dismantle");
	if (currentType == ArkWidgetType::Dismantle)
		reinforceLabel->setText(kDismantleLabel.get());
	else
		reinforceLabel->setText(kUpgradeLabel.get());
}

void ArkWidget::applyCurrentTypeLayout()
{
	if (upgradeWidget == nullptr)
		return;

	if (transformSymbolLabel != nullptr)
	{
		static WString kPlus(L"+");
		static WString kArrow(L"->");
		transformSymbolLabel->setText(
			(currentType == ArkWidgetType::Dismantle) ? kArrow.get() : kPlus.get());
	}

	const bool showRateLabels = (currentType == ArkWidgetType::UpgradeEq);
	for (int i = 0; i < 3; ++i)
	{
		if (rateLabels[i] != nullptr)
			rateLabels[i]->setVisible(showRateLabels);
	}

	const int materialSlotCount = getMaterialSlotCountForType(currentType);
	static const int16_t kMatXFor3[kMaxMaterialSlotCount] = { 54, 144, 237, 0, 0 };
	static const int16_t kMatXFor5[kMaxMaterialSlotCount] = { 24, 84, 144, 204, 264 };
	const int16_t* matX = (materialSlotCount <= 3) ? kMatXFor3 : kMatXFor5;
	constexpr int16_t kMatY = 181;
	constexpr int16_t kQtyY = 225;

	for (int i = 0; i < kMaxMaterialSlotCount; ++i)
	{
		const bool visible = i < materialSlotCount;
		const int slotIdx = i + 1;
		if (slotIdx < cachedMainSlotCount && cachedMainSlots[slotIdx] != nullptr)
		{
			cachedMainSlots[slotIdx]->setVisible(visible);
			if (visible)
				cachedMainSlots[slotIdx]->setWidgetPosition(matX[i], kMatY);
			else
				cachedMainSlots[slotIdx]->setIconProperties(nullptr);
		}

		if (materialLabels[i] != nullptr)
		{
			materialLabels[i]->setVisible(visible);
			if (visible)
				materialLabels[i]->setWidgetPosition(matX[i], kQtyY);
			else
				materialLabels[i]->setText((new WString(L""))->get());
		}
	}
}

void ArkWidget::showGameModalOverlay()
{
	GameModalOverlay::Show(500, 0x30, 0x20, 0x00, 0x3F);
}

void ArkWidget::hideGameModalOverlay()
{
	GameModalOverlay::Hide();
}

bool ArkWidget::isValidType(ArkWidgetType type)
{
	return GetWindowTypeValue(type) >= 0;
}

int ArkWidget::getMaterialSlotCountForType(ArkWidgetType type) noexcept
{
	switch (type)
	{
	case ArkWidgetType::Dismantle:
		return 5;
	case ArkWidgetType::UpgradeEq:
	default:
		return 3;
	}
}

bool ArkWidget::TryParseWindowType(int packetValue, ArkWidgetType& outType) noexcept
{
	switch (packetValue)
	{
	case 0:
		outType = ArkWidgetType::UpgradeEq;
		return true;
	case 1:
		outType = ArkWidgetType::Dismantle;
		return true;
	default:
		return false;
	}
}

int ArkWidget::GetWindowTypeValue(ArkWidgetType type) noexcept
{
	switch (type)
	{
	case ArkWidgetType::UpgradeEq:
		return 0;
	case ArkWidgetType::Dismantle:
		return 1;
	default:
		return -1;
	}
}

wchar_t* ArkWidget::getTitleForType(ArkWidgetType type)
{
	static WString kSpecialTitle(L"Special scroll upgrade");
	static WString kDismantleTitle(L"Dismantle");
	static WString kDefaultTitle(L"Ark Widget");

	switch (type)
	{
	case ArkWidgetType::UpgradeEq:
	{
		return kSpecialTitle.get();
	}
	case ArkWidgetType::Dismantle:
	{
		return kDismantleTitle.get();
	}
	default:
	{
		return kDefaultTitle.get();
	}
	}
}

UpgradeRequirements ArkWidget::getStaticRequirements(ArkWidgetType type)
{
	switch (type)
	{
	case ArkWidgetType::UpgradeEq:
		return UpgradeRequirements{ 500, 20, 1, 1000, 0, 0 };
	case ArkWidgetType::Dismantle:
		return UpgradeRequirements{ 0, 0, 0, 0, 0, 0 };
	default:
		return UpgradeRequirements{ 500, 20, 1, 1000, 0, 0 };
	}
}

void ArkWidget::observeEquipmentSlotIconChange(const char* /*reason*/)
{
	if (cachedMainSlotCount < 1 || cachedMainSlots[0] == nullptr)
		return;

	auto* slot = cachedMainSlots[0];
	void* currentIcon = slot->getIconProperties();

	if (!hasObservedEquipmentSlotIcon)
	{
		hasObservedEquipmentSlotIcon = true;
		previousEquipmentSlotIcon = currentIcon;
		return;
	}

	if (currentIcon == previousEquipmentSlotIcon)
	{
		if (currentIcon != nullptr)
		{
			const int detectedUpgrade = readUpgradeFromIcon(reinterpret_cast<IconProperties*>(currentIcon));
			if (detectedUpgrade != currentEquipmentUpgrade)
			{
				currentEquipmentUpgrade = detectedUpgrade;
				applyUpgradeProfile(currentEquipmentUpgrade);
				applyMaterialIcons();
				updateMaterialQuantities();
			}
		}
		return;
	}

	previousEquipmentSlotIcon = currentIcon;

	if (currentIcon != nullptr)
	{
		const int detectedUpgrade = readUpgradeFromIcon(reinterpret_cast<IconProperties*>(currentIcon));
		currentEquipmentUpgrade = detectedUpgrade;
		invalidateMaterialIconCache();
		applyUpgradeProfile(currentEquipmentUpgrade);
		applyMaterialIcons();
		updateMaterialQuantities();
	}
	else
	{
		currentEquipmentUpgrade = 0;
		draggedInventoryType = -1;
		applyUpgradeProfile(currentEquipmentUpgrade);

		// Item removed - clear material slots and labels.
		clearMaterialSlotIcons();
		clearMaterialLabels();
		invalidateMaterialIconCache();
	}
}
