#include "BattlePassManager.h"

#include "../../../MemoryHelper/TrampolineHook.h"

#include <Windows.h>
#include <array>
#include <cstring>
#include <string>
#include <string_view>

namespace
{
	constexpr uintptr_t kBattlePassRowRenderHookRva = 0x1cefa8u;
	constexpr size_t kBattlePassRowRenderHookLength = 7u;
	constexpr uintptr_t kBattlePassAnsiAssignFunctionRva = 0x00005af4u;
	constexpr size_t kBattlePassVisibleRowCount = 9;
	constexpr uintptr_t kBattlePassDescriptionLabelOffset = 0x168u;
	constexpr uintptr_t kBattlePassDescriptionTextFieldOffset = 0x88u;

#pragma pack(push, 1)
	struct BattlePassMissionRow
	{
		int16_t MissionSelectId;   // 0x00
		int16_t MissionType;       // 0x02
		int16_t MissionGroup;      // 0x04
		int16_t Unknown06;         // 0x06
		int16_t Unknown08;         // 0x08
		int16_t RowState;          // 0x0A
		int32_t CurrentValue;      // 0x0C
		int32_t TargetValue;       // 0x10
		int32_t ParamValue;        // 0x14
		int32_t AuxIconValue;      // 0x18
		int32_t AuxIconVariant;    // 0x1C
		int32_t RawStatusValue;    // 0x20
		char* ParamText;           // 0x24
	};
#pragma pack(pop)

	static_assert(sizeof(BattlePassMissionRow) == 0x28, "Unexpected battlepass row size");

	BattlePassManager* gActiveBattlePassManager = nullptr;
	TrampolineHook* gBattlePassRowRenderHook = nullptr;
	uintptr_t gBattlePassRowRenderHookAddress = 0;
	bool gBattlePassOverrideAppliedLogged = false;

	[[nodiscard]] std::wstring AnsiToWide(const char* text)
	{
		if (text == nullptr || *text == '\0')
			return {};

		const int length = MultiByteToWideChar(CP_ACP, 0, text, -1, nullptr, 0);
		if (length <= 1)
			return {};

		std::wstring wide(static_cast<size_t>(length), L'\0');
		MultiByteToWideChar(CP_ACP, 0, text, -1, wide.data(), length);
		if (!wide.empty() && wide.back() == L'\0')
			wide.pop_back();
		return wide;
	}

	[[nodiscard]] std::string WideToAnsi(std::wstring_view text)
	{
		if (text.empty())
			return {};

		const int length = WideCharToMultiByte(CP_ACP, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
		if (length <= 0)
			return {};

		std::string ansi(static_cast<size_t>(length), '\0');
		WideCharToMultiByte(CP_ACP, 0, text.data(), static_cast<int>(text.size()), ansi.data(), length, nullptr, nullptr);
		return ansi;
	}

	[[nodiscard]] char* StoreDelphiAnsiText(std::vector<uint8_t>& storage, std::string_view text)
	{
		const auto byteLength = static_cast<uint32_t>(text.size());
		storage.resize(sizeof(uint32_t) + byteLength + 1);

		std::memcpy(storage.data(), &byteLength, sizeof(byteLength));
		if (byteLength != 0)
			std::memcpy(storage.data() + sizeof(uint32_t), text.data(), byteLength);

		auto* buffer = reinterpret_cast<char*>(storage.data() + sizeof(uint32_t));
		buffer[text.size()] = '\0';
		return buffer;
	}

	void AssignBattlePassAnsiText(uintptr_t destination, const char* text)
	{
		if (destination == 0 || text == nullptr)
			return;

		const auto exeBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
		if (exeBase == 0)
			return;

		void* assignFunction = reinterpret_cast<void*>(exeBase + kBattlePassAnsiAssignFunctionRva);
		__asm
		{
			mov eax, destination
			mov edx, text
			mov ecx, assignFunction
			call ecx
		}
	}

	void ReplaceAll(std::wstring& text, const std::wstring& token, const std::wstring& value)
	{
		size_t position = 0;
		while ((position = text.find(token, position)) != std::wstring::npos)
		{
			text.replace(position, token.size(), value);
			position += value.size();
		}
	}

	void __stdcall ApplyMissionTextOverrideForCurrentRow(uintptr_t widgetAddress, BattlePassMissionRow* row, uintptr_t rowIndex)
	{
		if (gActiveBattlePassManager == nullptr || row == nullptr)
			return;
		gActiveBattlePassManager->ApplyMissionTextOverrideForRenderedRow(widgetAddress, row, rowIndex);
	}

	extern "C" __declspec(naked) void BattlePassRowRenderHook()
	{
		__asm
		{
			push ebx
			push edi
			push esi
			call ApplyMissionTextOverrideForCurrentRow
			ret
		}
	}
}

BattlePassManager::BattlePassManager(const BattlePassManagerConfig& Config) noexcept
	: Manager(Config, "BattlePassManager")
{
}

bool BattlePassManager::initialize() noexcept
{
	if (config.MissionTextOverrides.empty())
	{
		Logger::Log("No battlepass mission text overrides configured");
		return true;
	}

	const auto exeBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
	if (exeBase == 0)
	{
		Logger::Error("Failed resolving executable base");
		return false;
	}

	gBattlePassRowRenderHookAddress = exeBase + kBattlePassRowRenderHookRva;
	gBattlePassRowRenderHook = new TrampolineHook(
		reinterpret_cast<LPVOID>(gBattlePassRowRenderHookAddress),
		reinterpret_cast<LPVOID>(BattlePassRowRenderHook),
		static_cast<int>(kBattlePassRowRenderHookLength),
		true);

	if (*reinterpret_cast<BYTE*>(gBattlePassRowRenderHookAddress) != 0xE9)
	{
		const uintptr_t failedAddress = gBattlePassRowRenderHookAddress;
		delete gBattlePassRowRenderHook;
		gBattlePassRowRenderHook = nullptr;
		gBattlePassRowRenderHookAddress = 0;
		Logger::Error("Failed installing Battle Pass row render hook at %p", reinterpret_cast<void*>(failedAddress));
		return true;
	}

	gActiveBattlePassManager = this;
	Logger::Log("Installed Battle Pass row render hook at %p", reinterpret_cast<void*>(gBattlePassRowRenderHookAddress));
	return true;
}

bool BattlePassManager::unload() noexcept
{
	delete gBattlePassRowRenderHook;
	gBattlePassRowRenderHook = nullptr;
	gBattlePassRowRenderHookAddress = 0;
	gBattlePassOverrideAppliedLogged = false;
	if (gActiveBattlePassManager == this)
		gActiveBattlePassManager = nullptr;

	return true;
}

void BattlePassManager::tick() noexcept
{
}

std::wstring BattlePassManager::BuildDescriptionText(int16_t missionType, int16_t missionGroup, int32_t currentValue,
	int32_t targetValue, int32_t paramValue, int32_t rawStatusValue, const char* paramText) const
{
	const auto it = config.MissionTextOverrides.find(missionType);
	if (it == config.MissionTextOverrides.end())
		return {};

	std::wstring description = it->second.DescriptionTemplate;
	if (description.empty())
		return {};

	ReplaceAll(description, L"{type}", std::to_wstring(missionType));
	ReplaceAll(description, L"{group}", MissionGroupName(missionGroup));
	ReplaceAll(description, L"{current}", std::to_wstring(currentValue));
	ReplaceAll(description, L"{target}", std::to_wstring(targetValue));
	ReplaceAll(description, L"{param}", std::to_wstring(paramValue));
	ReplaceAll(description, L"{raw_status}", std::to_wstring(rawStatusValue));
	ReplaceAll(description, L"{param_text}", AnsiToWide(paramText));
	return description;
}

std::wstring BattlePassManager::MissionGroupName(int16_t missionGroup)
{
	switch (missionGroup)
	{
	case 0:
		return L"Daily";
	case 1:
		return L"Weekly";
	case 2:
		return L"Seasonal";
	default:
		return L"Unknown";
	}
}

void BattlePassManager::ApplyMissionTextOverrideForRenderedRow(uintptr_t widgetAddress, const void* rowPtr, uintptr_t rowIndex) noexcept
{
	if (rowIndex >= kBattlePassVisibleRowCount)
		return;
	if (widgetAddress == 0 || rowPtr == nullptr)
		return;

	const auto* row = reinterpret_cast<const BattlePassMissionRow*>(rowPtr);
	if (config.MissionTextOverrides.find(row->MissionType) == config.MissionTextOverrides.end())
		return;

	auto* descriptionWidgetSlot = reinterpret_cast<uintptr_t*>(widgetAddress + kBattlePassDescriptionLabelOffset + rowIndex * sizeof(void*));
	if (descriptionWidgetSlot == nullptr || *descriptionWidgetSlot == 0)
		return;

	const std::wstring text = BuildDescriptionText(
		row->MissionType, row->MissionGroup, row->CurrentValue, row->TargetValue, row->ParamValue, row->RawStatusValue, row->ParamText);
	if (text.empty())
		return;

	const std::string ansiText = WideToAnsi(text);
	if (ansiText.empty())
		return;

	char* delphiText = StoreDelphiAnsiText(textStorage_[rowIndex], ansiText);
	if (delphiText == nullptr)
		return;

	AssignBattlePassAnsiText(*descriptionWidgetSlot + kBattlePassDescriptionTextFieldOffset, delphiText);
	if (!gBattlePassOverrideAppliedLogged)
	{
		Logger::Log("Applied Battle Pass text override for mission type %d on visible row %u", row->MissionType, static_cast<unsigned int>(rowIndex));
		gBattlePassOverrideAppliedLogged = true;
	}
}
