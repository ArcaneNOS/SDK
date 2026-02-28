// This file contains inline __asm blocks (Delphi register-convention calls).
// Disable whole-program optimisation for this TU to prevent LTCG ICEs.
#pragma optimize("", off)

#include "ArkWidget.h"

#include "Api/DelphiClasses/ClassSearcher.h"
#include "Api/DelphiClasses/TEWGraphicButtonWidget.h"
#include "Api/Properties/Logical/String.h"
#include "Utils/GameModalOverlay.h"
#include "Utils/Logger.h"

#include <Windows.h>
#include <string>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <cstdlib>
#include <fstream>
#include <cctype>
#include <sstream>
#include <vector>

namespace
{
	ArkWidget* gArkWidgetInstance = nullptr;
	constexpr int kArkConfigResourceId = 101;
	constexpr int kMaxConfiguredUpgrade = 15;

	std::string safeAnsiPreview(const char* text, size_t maxLen = 96)
	{
		if (text == nullptr || IsBadReadPtr(text, 1))
			return "(null)";

		std::string out;
		out.reserve(maxLen + 3);
		for (size_t i = 0; i < maxLen; ++i)
		{
			if (IsBadReadPtr(text + i, 1))
			{
				out += "...";
				break;
			}
			const unsigned char ch = static_cast<unsigned char>(text[i]);
			if (ch == 0)
				break;
			out.push_back(std::isprint(ch) ? static_cast<char>(ch) : '.');
		}
		return out;
	}

	std::string trimAscii(std::string value)
	{
		const char* ws = " \t\r\n";
		const size_t begin = value.find_first_not_of(ws);
		if (begin == std::string::npos)
			return "";
		const size_t end = value.find_last_not_of(ws);
		return value.substr(begin, end - begin + 1);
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
		*reinterpret_cast<Bgra*>(d + 0x41) = *reinterpret_cast<Bgra*>(s + 0x41); // widgetBgra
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

	// Calls the game's item-database lookup (FUN_004d26e8, Delphi register conv: EAX=db EDX=vnum).
	// Returns the raw item prototype pointer for the given vnum, or nullptr if not found.
	// The prototype layout starts with a 4-byte id, then fields matching ItemDataProperties:
	//   +0x4a = item type (uint16), +0x5c = item sub-type (uint16), +0x38 = name (char*).
	void* getItemPrototype(uint32_t vnum) noexcept
	{
		static constexpr uintptr_t kItemDBGlobal = 0x00787a34; // *(void**) here = item list object
		static constexpr uintptr_t kFnGetProto   = 0x004d26e8; // FUN_004d26e8

		if (vnum == 0)
			return nullptr;

		void* itemDB = *reinterpret_cast<void**>(kItemDBGlobal);
		if (itemDB == nullptr || IsBadReadPtr(itemDB, 4))
			return nullptr;

		void* result = nullptr;
		__try
		{
			uintptr_t fn = kFnGetProto;
			__asm
			{
				push ebx
				push esi
				push edi
				mov eax, itemDB
				mov edx, vnum
				call fn
				mov result, eax
				pop edi
				pop esi
				pop ebx
			}
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = nullptr;
		}
		return result;
	}

	constexpr uintptr_t kItemProtoNotFound = 0x00781890;

	bool isValidItemPrototype(void* proto) noexcept
	{
		if (proto == nullptr)
			return false;
		const uintptr_t p = reinterpret_cast<uintptr_t>(proto);
		if (p == kItemProtoNotFound)
			return false;
		return !IsBadReadPtr(proto, 0x60);
	}

	uint16_t getItemImageIdFromProto(void* proto) noexcept
	{
		if (!isValidItemPrototype(proto))
			return 0;
		uint16_t result = 0;
		__try
		{
			result = *reinterpret_cast<const uint16_t*>(
				reinterpret_cast<const uint8_t*>(proto) + 0x48);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = 0;
		}
		return result;
	}

	uint16_t getItemTypeRawFromProto(void* proto) noexcept
	{
		if (!isValidItemPrototype(proto))
			return 0;
		uint16_t result = 0;
		__try
		{
			result = *reinterpret_cast<const uint16_t*>(
				reinterpret_cast<const uint8_t*>(proto) + 0x4A);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = 0;
		}
		return result;
	}

	uint16_t getItemSubTypeFromProto(void* proto) noexcept
	{
		if (!isValidItemPrototype(proto))
			return 0;
		uint16_t result = 0;
		__try
		{
			result = *reinterpret_cast<const uint16_t*>(
				reinterpret_cast<const uint8_t*>(proto) + 0x5C);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = 0;
		}
		return result;
	}

	int32_t getItemRuntimeIdFromProto(void* proto) noexcept
	{
		if (!isValidItemPrototype(proto))
			return -1;
		int32_t result = -1;
		__try
		{
			result = *reinterpret_cast<const int32_t*>(proto);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = -1;
		}
		return result;
	}

	const char* getItemNamePtrFromProto(void* proto) noexcept
	{
		if (!isValidItemPrototype(proto))
			return nullptr;
		const char* result = nullptr;
		__try
		{
			result = *reinterpret_cast<const char* const*>(
				reinterpret_cast<const uint8_t*>(proto) + 0x38);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = nullptr;
		}
		return result;
	}

	void logMaterialProtoSnapshot(
		const char* phase,
		int index,
		uint32_t configuredId,
		uint32_t resolvedVnum,
		void* proto) noexcept
	{
		const int32_t runtimeId = getItemRuntimeIdFromProto(proto);
		const uint16_t imageId = getItemImageIdFromProto(proto);
		const uint16_t itemType = getItemTypeRawFromProto(proto);
		const uint16_t subType = getItemSubTypeFromProto(proto);
		const std::string name = safeAnsiPreview(getItemNamePtrFromProto(proto));

		Logger::Log(
			"ArkWidget: %s material[%d] configured=%u resolved=%u proto=%p id=%d imageId=%u type=%u subType=%u name='%s'",
			phase,
			index,
			configuredId,
			resolvedVnum,
			proto,
			runtimeId,
			imageId,
			itemType,
			subType,
			name.c_str());
	}

	void logMaterialIconSnapshot(const char* phase, int index, IconProperties* icon) noexcept
	{
		if (icon == nullptr)
		{
			Logger::Log("ArkWidget: %s material[%d] icon=null", phase, index);
			return;
		}

		const auto* raw = reinterpret_cast<const uint8_t*>(icon);
		void* itemProp = nullptr;
		int16_t imageId = 0;
		int8_t type = 0;
		int8_t rarity = 0;
		int16_t upgrade16 = 0;
		__try
		{
			itemProp = *reinterpret_cast<void* const*>(raw + 0x08);
			imageId = *reinterpret_cast<const int16_t*>(raw + 0x0C);
			type = *reinterpret_cast<const int8_t*>(raw + 0x10);
			rarity = *reinterpret_cast<const int8_t*>(raw + 0x1C);
			upgrade16 = *reinterpret_cast<const int16_t*>(raw + 0x1E);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			Logger::Error("ArkWidget: %s material[%d] icon=%p payload read exception", phase, index, icon);
			return;
		}

		Logger::Log(
			"ArkWidget: %s material[%d] icon=%p itemProp=%p imageId=%d type=%d rarity=%d upgrade=%d",
			phase,
			index,
			icon,
			itemProp,
			static_cast<int>(imageId),
			static_cast<int>(type),
			static_cast<int>(rarity),
			static_cast<int>(upgrade16));

		if (isValidItemPrototype(itemProp))
		{
			logMaterialProtoSnapshot(
				"icon-itemProp",
				index,
				static_cast<uint32_t>(imageId),
				static_cast<uint32_t>(getItemRuntimeIdFromProto(itemProp)),
				itemProp);
		}
	}


	// Some configs/users provide an image id while game APIs expect an item vnum.
	// Resolve configured id -> best matching item vnum by imageId when needed.
	uint32_t resolveConfiguredMaterialToVnum(uint32_t configuredId) noexcept
	{
		static std::unordered_map<uint32_t, uint32_t> cache;

		if (configuredId == 0)
			return 0;

		const auto it = cache.find(configuredId);
		if (it != cache.end())
			return it->second;

		uint32_t resolved = configuredId;
		void* directProto = getItemPrototype(configuredId);
		if (!isValidItemPrototype(directProto) || getItemImageIdFromProto(directProto) != configuredId)
		{
			uint32_t firstMatch = 0;
			for (uint32_t v = 1; v <= 0x7FFF; ++v)
			{
				void* proto = getItemPrototype(v);
				if (!isValidItemPrototype(proto))
					continue;
				if (getItemImageIdFromProto(proto) != configuredId)
					continue;

				firstMatch = v;
				break;
			}
			if (firstMatch != 0)
				resolved = firstMatch;
		}

		cache[configuredId] = resolved;
		if (resolved != configuredId)
			Logger::Log("ArkWidget: resolved configured material id %u -> item vnum %u",
				configuredId, resolved);
		return resolved;
	}

	// Build/refresh a widget icon payload via the game's native path (FUN_004ce8b0).
	// This updates all tooltip-relevant fields, not only image id.
	static __declspec(noinline) IconProperties* delphiBuildWidgetIconPayload(
		TNTIconWidget* widget,
		void* itemProto) noexcept
	{
		static constexpr uintptr_t kIconBuilderGlobal = 0x004cbc98;
		static constexpr uintptr_t kFnBuildIconPayload = 0x004ce8b0;

		if (widget == nullptr || itemProto == nullptr)
			return nullptr;

		IconProperties* result = nullptr;
		__try
		{
			int slotImageFieldAddr = reinterpret_cast<int>(reinterpret_cast<uint8_t*>(widget) + 0xB0);
			int builderSelf = *reinterpret_cast<int*>(kIconBuilderGlobal);
			const uint16_t imageId = *reinterpret_cast<const uint16_t*>(
				reinterpret_cast<const uint8_t*>(itemProto) + 0x4A);
			const int16_t itemSubType = *reinterpret_cast<const int16_t*>(
				reinterpret_cast<const uint8_t*>(itemProto) + 0x5C);
			uintptr_t fn = kFnBuildIconPayload;

			// Native widget code mirrors subtype at widget+0xB6 before building the payload.
			*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(widget) + 0xB6) = itemSubType;

			__asm
			{
				push ebx
				push esi
				push edi
				push imageId
				mov eax, builderSelf
				mov edx, slotImageFieldAddr
				mov ecx, itemProto
				call fn
				pop edi
				pop esi
				pop ebx
			}

			result = *reinterpret_cast<IconProperties**>(slotImageFieldAddr);
			if (result != nullptr)
				*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(result) + 0x20) = -1;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			result = nullptr;
		}
		return result;
	}

	static IconProperties* buildMaterialIconFromVnum(
		TNTIconWidget* widget,
		uint32_t vnum,
		uint32_t* resolvedVnumOut = nullptr,
		void** resolvedProtoOut = nullptr) noexcept
	{
		if (widget == nullptr || vnum == 0)
			return nullptr;

		const uint32_t resolvedVnum = resolveConfiguredMaterialToVnum(vnum);
		if (resolvedVnumOut != nullptr)
			*resolvedVnumOut = resolvedVnum;

		void* proto = getItemPrototype(resolvedVnum);
		if (resolvedProtoOut != nullptr)
			*resolvedProtoOut = proto;
		if (!isValidItemPrototype(proto))
			return nullptr;

		IconProperties* icon = delphiBuildWidgetIconPayload(widget, proto);
		// Preserve configured icon id even when we resolved via image-id -> vnum mapping.
		if (icon != nullptr && resolvedVnum != vnum)
			icon->setImageId(static_cast<int16_t>(vnum));
		return icon;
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
	if (!initialized)
		Logger::Error("ArkWidget: failed to create custom upgrade widget");
	else
		Logger::Log("ArkWidget initialized (widget=%p parent=%p)", upgradeWidget, Parent);

	return initialized;
}

void ArkWidget::Show(ArkWidgetType type)
{
	if (!initialized || upgradeWidget == nullptr || !isValidType(type))
	{
		Logger::Error(
			"ArkWidget show rejected (initialized=%d widget=%p type=%d)",
			initialized ? 1 : 0,
			upgradeWidget,
			static_cast<int>(type));
		return;
	}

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
	refreshTitle();

	// Open with an empty state.
	clearMainSlotIcons();
	clearMaterialLabels();

	showInventory();
	applyNativeSlotVisualStyleFromInventory();
	configureEquipmentDropSlot();
	observeEquipmentSlotIconChange("show");
	centerWidgets();

	Logger::Log("ArkWidget shown (type=%d)", static_cast<int>(type));
}

void ArkWidget::Hide()
{
	hideGameModalOverlay();
	hideInventory();
	previousEquipmentSlotIcon = nullptr;
	hasObservedEquipmentSlotIcon = false;
	materialsApplied = false;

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

	Logger::Log(
		"ArkWidget reinforce click: type=%d gold=%d cella=%d gem=%d success=%d fixed=%d fail=%d",
		static_cast<int>(currentType),
		currentReq.gold,
		currentReq.cella,
		currentReq.gem,
		currentReq.successRate,
		currentReq.fixedRate,
		currentReq.failRate);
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
	for (int i = 0; i < 3; ++i)
	{
		const int slotIdx = i + 1;
		if (slotIdx < cachedMainSlotCount && cachedMainSlots[slotIdx] != nullptr)
			cachedMainSlots[slotIdx]->setIconProperties(nullptr);
	}
}

void ArkWidget::clearMaterialLabels()
{
	for (int i = 0; i < 3; ++i)
	{
		if (materialLabels[i] != nullptr)
			materialLabels[i]->setText((new WString(L""))->get());
	}
}

bool ArkWidget::applyMaterialIconAtIndex(int index, const char* phase, bool setOnSlot, bool verboseLog)
{
	if (index < 0 || index >= 3)
		return false;

	const int slotIdx = index + 1;
	if (slotIdx >= cachedMainSlotCount || cachedMainSlots[slotIdx] == nullptr)
		return false;
	if (materialData[index].vnum == 0)
		return false;

	const uint32_t configuredId = static_cast<uint32_t>(materialData[index].vnum);
	uint32_t resolvedVnum = 0;
	void* resolvedProto = nullptr;

	IconProperties* icon = buildMaterialIconFromVnum(
		cachedMainSlots[slotIdx],
		configuredId,
		&resolvedVnum,
		&resolvedProto);
	logMaterialProtoSnapshot(phase, index, configuredId, resolvedVnum, resolvedProto);

	if (icon == nullptr)
	{
		Logger::Error("ArkWidget: material[%d] icon build failed (vnum=%d)", index, materialData[index].vnum);
		return false;
	}

	cachedMaterialIcons[index] = icon;
	logMaterialIconSnapshot(phase, index, cachedMaterialIcons[index]);

	if (verboseLog)
	{
		Logger::Log("ArkWidget: material[%d] apply slot=%p icon=%p vnum=%d qty=%d",
			index,
			cachedMainSlots[slotIdx],
			cachedMaterialIcons[index],
			materialData[index].vnum,
			materialData[index].baseQuantity);
	}

	if (setOnSlot)
	{
		cachedMainSlots[slotIdx]->setIconProperties(cachedMaterialIcons[index]);
		auto* coverIcon = reinterpret_cast<TNTCoverIcon*>(cachedMainSlots[slotIdx]);
		coverIcon->setUseFilter(false);
		cachedMainSlots[slotIdx]->setHandlingClick(true);
	}
	return true;
}

void ArkWidget::Tick()
{
	if (!initialized || upgradeWidget == nullptr || !upgradeWidget->isVisible())
		return;

	observeEquipmentSlotIconChange("tick");
	tickTopDragSlotEqInfoRightClick();
}

void ArkWidget::SetMainSlotItem(int slotIndex, int16_t vnum, int8_t upgrade, int8_t rarity)
{
	if (slotIndex < 0 || slotIndex >= cachedMainSlotCount)
		return;
	auto* slot = cachedMainSlots[slotIndex];
	if (slot == nullptr)
		return;

	if (slotIndex == 0)
	{
		currentEquipmentUpgrade = static_cast<int>(upgrade);
		setTopDragEqInfoSourceSlot(-1);
		applyUpgradeProfile(currentEquipmentUpgrade);
	}

	auto* icon = new IconProperties();
	std::memset(icon, 0, sizeof(IconProperties));
	icon->setImageId(vnum);
	*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(icon) + 0x0E) = -1;
	*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(icon) + 0x20) = -1;
	*reinterpret_cast<int8_t*>(reinterpret_cast<uint8_t*>(icon) + 0x1C) = rarity;
	*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(icon) + 0x1E) = upgrade;
	slot->setIconProperties(icon);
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
	if (index < 0 || index >= 3)
		return;

	materialData[index].vnum = vnum;
	materialData[index].baseQuantity = baseQuantity;
	invalidateMaterialIconCache();

	// If an item is already in the equipment slot, apply the icon immediately
	if (cachedMainSlotCount > 0 && cachedMainSlots[0] != nullptr
		&& cachedMainSlots[0]->getIconProperties() != nullptr)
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
	for (int i = 0; i < 3; i++)
	{
		applyMaterialIconAtIndex(i, "apply", true, true);
	}
	materialsApplied = true;
}

void ArkWidget::invalidateMaterialIconCache()
{
	for (int i = 0; i < 3; i++)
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
	constexpr int kMaxEconomyValue = 2000000000;
	constexpr int kMinRatePerMille = 0;
	constexpr int kMaxRatePerMille = 1000;

	if (loadExternalArkConfig(rawConfig, &configSource))
	{
		hasExternalConfig = parseArkConfigText(rawConfig, iniValues);
		if (!hasExternalConfig)
			Logger::Error("ArkWidget: external config found but invalid (%s); falling back to embedded/default",
				configSource.c_str());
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

	static constexpr MaterialKeys kMaterialKeys[3] = {
		{ "material1_vnum", "material1_amount" },
		{ "material2_vnum", "material2_amount" },
		{ "material3_vnum", "material3_amount" },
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

			for (int i = 0; i < 3; ++i)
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

	upgradeProfiles.clear();
	for (int up = 0; up <= kMaxConfiguredUpgrade; ++up)
	{
		const std::string section = typedUpgradePrefix + std::to_string(up);
		const std::string legacySection = "upgrade_" + std::to_string(up);
		upgradeProfiles[up] = readProfileSection(
			section.c_str(),
			useLegacySections ? legacySection.c_str() : nullptr,
			defaultProfile);
	}

	if (!hasExternalConfig && !hasEmbeddedConfig)
		Logger::Error("ArkWidget: no valid external/embedded upgrade config found; using built-in defaults");

	Logger::Log(
		"ArkWidget: loaded upgrade config type=%d source='%s' ext=%d embed=%d resource=%d bytes=%d typedDefault='%s' legacy=%d default: m1=%d x%d m2=%d x%d m3=%d x%d success=%d fixed=%d fail=%d)",
		windowTypeValue,
		configSource.c_str(),
		hasExternalConfig ? 1 : 0,
		hasEmbeddedConfig ? 1 : 0,
		kArkConfigResourceId,
		static_cast<int>(rawConfig.size()),
		typedDefaultSection.c_str(),
		useLegacySections ? 1 : 0,
		defaultProfile.materials[0].vnum, defaultProfile.materials[0].baseQuantity,
		defaultProfile.materials[1].vnum, defaultProfile.materials[1].baseQuantity,
		defaultProfile.materials[2].vnum, defaultProfile.materials[2].baseQuantity,
		defaultProfile.req.successRate, defaultProfile.req.fixedRate, defaultProfile.req.failRate);
	return true;
}

void ArkWidget::applyUpgradeProfile(int upgrade)
{
	UpgradeProfile profile = hasDefaultProfile ? defaultProfile : makeBuiltinProfile(currentType);

	const auto it = upgradeProfiles.find(upgrade);
	if (it != upgradeProfiles.end() && it->second.valid)
		profile = it->second;

	bool materialChanged = false;
	for (int i = 0; i < 3; ++i)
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

	Logger::Log(
		"ArkWidget: applied upgrade profile +%d => m1=%d x%d m2=%d x%d m3=%d x%d success=%d fixed=%d fail=%d",
		upgrade,
		materialData[0].vnum, materialData[0].baseQuantity,
		materialData[1].vnum, materialData[1].baseQuantity,
		materialData[2].vnum, materialData[2].baseQuantity,
		currentReq.successRate, currentReq.fixedRate, currentReq.failRate);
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
	for (int i = 0; i < 3; i++)
	{
		if (materialLabels[i] == nullptr)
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

	Logger::Log("ArkWidget::updateDisplay: gold=%d cella=%d gem=%d success=%d fixed=%d fail=%d level=%d",
		currentReq.gold, currentReq.cella, currentReq.gem,
		currentReq.successRate, currentReq.fixedRate, currentReq.failRate,
		currentEquipmentUpgrade);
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

	auto* plusLabel = new TEWLabel(
		upgradeWidget,
		Border(154, 140, 21, 21),
		TextStyle(3),
		TextPosition(0, 0, 20, 20, new WString(L"+"), true)
	);
	upgradeWidget->addWidget(plusLabel);
	plusLabel->setVisible(true);

	const int16_t kRateY[3] = { 75, 90, 105 };
	static const int16_t kMatX[3] = { 54, 144, 237 };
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
	for (int i = 0; i < 3; ++i)
	{
		auto* cover = new TNTCoverIcon(
			upgradeWidget,
			Border(kMatX[i], kMatY, 42, 42),
			Bgra(0xFF, 0xFF, 0xFF, 0x8F)
		);
		cover->setUseFilter(false);
		cover->setHandlingClick(true);
		cover->setIconProperties(nullptr); // clear garbage image from C++ ctor
		upgradeWidget->addWidget(cover);
		cover->setVisible(true);
		cachedMainSlots[i + 1] = cover;
	}
	cachedMainSlotCount = 4;
	slotVisualStyleCopied = false;
	configureEquipmentDropSlot();

	constexpr int16_t kQtyY = 225;
	for (int i = 0; i < 3; ++i)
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

	setDirectChildrenVisible(upgradeWidget, false);
	if (reinforceLabel != nullptr)
		reinforceLabel->setVisible(false); // grandchild — not reached by setDirectChildrenVisible
	upgradeWidget->setVisible(false);
	refreshTitle();

	Logger::Log("ArkWidget: custom form created at %p", upgradeWidget);
	return true;
}

void ArkWidget::showInventory()
{
	if (rootParent == nullptr)
		return;

	auto results = rootParent->findClasses(std::string("TNTCharacterInventoryInfoWidget"));
	if (results.empty())
	{
		Logger::Error("ArkWidget: inventory widget not found");
		return;
	}

	inventoryWidget = results[0];
	inventoryWasAlreadyVisible = inventoryWidget->isVisible();

	inventoryOriginalIndex = rootParent->getChildIndex(inventoryWidget);
	rootParent->removeWidget(inventoryWidget);
	rootParent->addWidget(inventoryWidget);

	inventoryWidget->setVisible(true);
	Logger::Log("ArkWidget: inventory shown (wasAlreadyVisible=%d origIndex=%d)",
		inventoryWasAlreadyVisible ? 1 : 0, inventoryOriginalIndex);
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
}

ArkWidget::UpgradeProfile ArkWidget::makeBuiltinProfile(ArkWidgetType type)
{
	UpgradeProfile profile{};
	profile.valid = true;
	profile.req = getStaticRequirements(type);
	profile.materials[0] = { 2810, 3 };
	profile.materials[1] = { 2809, 10 };
	profile.materials[2] = { 2004, 100 };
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

	const auto* raw = reinterpret_cast<const uint8_t*>(sourceIcon);
	const int16_t vnum = *reinterpret_cast<const int16_t*>(raw + 0x0C);
	const int8_t upgrade = *reinterpret_cast<const int8_t*>(raw + 0x23);
	const int8_t rarity = *reinterpret_cast<const int8_t*>(raw + 0x22);

	Logger::Log("ArkWidget: DROP item vnum=%d upgrade=%d rarity=%d sender=%p sourceSlot=%d",
		static_cast<int>(vnum), static_cast<int>(upgrade), static_cast<int>(rarity),
		senderWidget, static_cast<int>(getTopDragEqInfoSourceSlot()));

	auto* newIcon = cloneIconProperties(sourceIcon);
	if (newIcon == nullptr)
	{
		Logger::Error("ArkWidget: DROP failed to clone icon properties");
		return;
	}

	slot->setIconProperties(newIcon);
	Logger::Log("ArkWidget: DROP icon copied to equipment slot successfully");
}

void ArkWidget::onTopDragSlotClickRelease(TNTDragIconWidget* slot, void* sender) noexcept
{
	Logger::Log("ArkWidget: CLICK callback fired slot=%p sender=%p", slot, sender);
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
	{
		Logger::Error(
			"ArkWidget: slot style copy failed (drag=%u cover=%u icon=%u)",
			static_cast<unsigned>(dragMatches.size()),
			static_cast<unsigned>(coverMatches.size()),
			static_cast<unsigned>(iconMatches.size()));
		return;
	}

	TLBSWidget* coverTemplateWidget = !coverMatches.empty() ? coverMatches.front() : dragTemplateWidget;
	auto* dragTemplate = reinterpret_cast<TNTIconWidget*>(dragTemplateWidget);
	TNTIconWidget* coverTemplate = reinterpret_cast<TNTIconWidget*>(coverTemplateWidget);
	copyIconVisualStyle(cachedMainSlots[0], dragTemplate);

	for (int i = 1; i <= 3; ++i)
	{
		if (cachedMainSlots[i] == nullptr)
			continue;
		copyIconVisualStyle(cachedMainSlots[i], coverTemplate);

		auto* dstCover = reinterpret_cast<TNTCoverIcon*>(cachedMainSlots[i]);
		if (coverTemplateWidget != nullptr)
		{
			auto* srcCover = reinterpret_cast<TNTCoverIcon*>(coverTemplateWidget);
			dstCover->setFilter(srcCover->getFilter());
			dstCover->setUseFilter(srcCover->getUseFilter());
		}
	}

	slotVisualStyleCopied = true;
	Logger::Log(
		"ArkWidget: applied native slot visual style (drag=%u cover=%u icon=%u dragTemplate=%p coverTemplate=%p)",
		static_cast<unsigned>(dragMatches.size()),
		static_cast<unsigned>(coverMatches.size()),
		static_cast<unsigned>(iconMatches.size()),
		dragTemplateWidget,
		coverTemplateWidget);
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

bool ArkWidget::TryParseWindowType(int packetValue, ArkWidgetType& outType) noexcept
{
	switch (packetValue)
	{
	case 0:
		outType = ArkWidgetType::UpgradeEq;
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
	default:
		return -1;
	}
}

wchar_t* ArkWidget::getTitleForType(ArkWidgetType type)
{
	static WString kSpecialTitle(L"Special scroll upgrade");
	static WString kDefaultTitle(L"Ark Widget");

	switch (type)
	{
	case ArkWidgetType::UpgradeEq:
	{
		return kSpecialTitle.get();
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
	default:
		return UpgradeRequirements{ 500, 20, 1, 1000, 0, 0 };
	}
}

void ArkWidget::observeEquipmentSlotIconChange(const char* reason)
{
	if (cachedMainSlotCount < 1 || cachedMainSlots[0] == nullptr)
		return;

	auto* slot = cachedMainSlots[0];
	void* currentIcon = slot->getIconProperties();
	const char* reasonLabel = (reason != nullptr) ? reason : "unknown";

	if (!hasObservedEquipmentSlotIcon)
	{
		hasObservedEquipmentSlotIcon = true;
		previousEquipmentSlotIcon = currentIcon;
		Logger::Log("ArkWidget: equipment slot baseline (%s) slot=%p icon=%p",
			reasonLabel, slot, currentIcon);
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
				Logger::Log("ArkWidget: equipment upgrade changed in-place -> +%d", currentEquipmentUpgrade);
			}
		}
		return;
	}

	Logger::Log("ArkWidget: equipment slot icon changed (%s) old=%p new=%p",
		reasonLabel, previousEquipmentSlotIcon, currentIcon);
	previousEquipmentSlotIcon = currentIcon;

	if (currentIcon != nullptr)
	{
		const int detectedUpgrade = readUpgradeFromIcon(reinterpret_cast<IconProperties*>(currentIcon));
		currentEquipmentUpgrade = detectedUpgrade;
		invalidateMaterialIconCache();
		applyUpgradeProfile(currentEquipmentUpgrade);
		Logger::Log("ArkWidget: equipment upgrade=%d (from dropped icon)", currentEquipmentUpgrade);
		applyMaterialIcons();
		updateMaterialQuantities();
		Logger::Log("ArkWidget: applied custom material icons after item drop");
	}
	else
	{
		currentEquipmentUpgrade = 0;
		applyUpgradeProfile(currentEquipmentUpgrade);

		// Item removed - clear material slots and labels.
		clearMaterialSlotIcons();
		clearMaterialLabels();
		invalidateMaterialIconCache();

		Logger::Log("ArkWidget: cleared material icons after item removal");
	}
}
