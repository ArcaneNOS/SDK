#pragma optimize("", off)

#include "RoleColorManager.h"
#include "../../../../Resolver/AddressBook.h"
#include "../../../DelphiClasses/TPlayerObjManager.h"
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace
{
	using RoleColorMap = std::unordered_map<uint16_t, uint32_t>;
	using RolePrefixMap = std::unordered_map<uint16_t, std::string>;
	constexpr uintptr_t kPlayerNameColorDrawSetupRva = 0x00179A2Cu;
	constexpr uintptr_t kPlayerReputationIconDrawSetupRva = 0x00179970u;
	constexpr int kRoleColorConfigResourceId = 102;
	constexpr uintptr_t kPlayerVisualRoleOffset = 0x20Cu;
	constexpr uintptr_t kPlayerReputationRankOffset = 0x210u;
	constexpr uintptr_t kPlayerNameAnsiOffset = 0x1F8u;
	constexpr uintptr_t kVisibleReputationIconRendererPtrRva = 0x0038B290u;
	constexpr uintptr_t kReputationIconTablePtrRva = 0x0038A010u;
	constexpr uintptr_t kNegativeReputationBasePtrRva = 0x003881E0u;
	constexpr uintptr_t kReputationIconSheetValueRva = 0x00386710u;
	constexpr uintptr_t kNativeExtraLeftIconTablePtrRva = 0x00389B20u;
	constexpr intptr_t kDrawColorLocalOffset = -0x10;
	constexpr intptr_t kDrawTextLocalOffset = -0x0C;
	constexpr uintptr_t kFnPackPointRva = 0x0005B5D8u;
	constexpr uintptr_t kFnBeginTransformRva = 0x000624C0u;
	constexpr uintptr_t kFnPushTransformRva = 0x00062530u;
	constexpr uintptr_t kFnEndTransformRva = 0x000624F0u;
	constexpr uintptr_t kFnBuildScaledIconTransformRva = 0x0005B8C8u;
	constexpr uintptr_t kFnDrawScaledIconRva = 0x00097A24u;
	constexpr uintptr_t kFnDrawScaledNameplateIconRva = 0x00097A30u;
	constexpr uintptr_t kFnSetupIconSheetRva = 0x00091C18u;
	constexpr int kExtraLeftNameplateIconGapPixels = 1;
	constexpr uintptr_t kNameDrawHookDeltaFromRepIconHook =
		kPlayerNameColorDrawSetupRva - kPlayerReputationIconDrawSetupRva;
	constexpr uintptr_t kLoadedIconImageIdOffset = 0xC8u;

	struct IconDimensions
	{
		uint16_t width;
		uint16_t height;
	};

	struct PendingColorEntry
	{
		std::string roleToken;
		std::string colorToken;
	};

	struct PendingPrefixEntry
	{
		std::string roleToken;
		std::string prefixToken;
	};

	RoleColorMap gRoleColorOverrides;
	RolePrefixMap gRolePrefixOverrides;
	std::unordered_set<uint16_t> gLoggedAppliedColorRoles;
	std::unordered_set<uint16_t> gLoggedAppliedPrefixRoles;
	std::atomic<int32_t> gArkRankNumber{ -1 };
	bool gLoggedExtraReputationIconDraw = false;

	constexpr uint32_t packTextColorArgb(
		const uint8_t red,
		const uint8_t green,
		const uint8_t blue,
		const uint8_t alpha = 0xFF) noexcept
	{
		// Ghidra confirms FUN_0045B5BC / FUN_00736974 build colors as 0xAARRGGBB.
		return
			(static_cast<uint32_t>(alpha) << 24) |
			(static_cast<uint32_t>(red) << 16) |
			(static_cast<uint32_t>(green) << 8) |
			static_cast<uint32_t>(blue);
	}

	std::string trimAscii(std::string value)
	{
		const char* whitespace = " \t\r\n";
		const size_t begin = value.find_first_not_of(whitespace);
		if (begin == std::string::npos)
			return "";

		const size_t end = value.find_last_not_of(whitespace);
		return value.substr(begin, end - begin + 1);
	}

	std::string toLowerAscii(std::string value)
	{
		std::transform(value.begin(), value.end(), value.begin(),
			[](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
		return value;
	}

	HMODULE getCurrentModuleHandle() noexcept
	{
		HMODULE module = nullptr;
		if (!GetModuleHandleExA(
			GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCSTR>(&getCurrentModuleHandle),
			&module))
			return nullptr;

		return module;
	}

	HMODULE getExeModuleHandle() noexcept
	{
		return GetModuleHandleA(nullptr);
	}

	void stripUtf8Bom(std::string& text)
	{
		if (text.size() >= 3 &&
			static_cast<unsigned char>(text[0]) == 0xEF &&
			static_cast<unsigned char>(text[1]) == 0xBB &&
			static_cast<unsigned char>(text[2]) == 0xBF)
		{
			text.erase(0, 3);
		}
	}

	std::string getParentDirectory(std::string path)
	{
		if (path.empty())
			return {};

		while (!path.empty() && (path.back() == '\\' || path.back() == '/'))
			path.pop_back();

		const size_t slash = path.find_last_of("\\/");
		if (slash == std::string::npos)
			return {};

		return path.substr(0, slash);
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

		stripUtf8Bom(output);

		return true;
	}

	bool loadEmbeddedRoleColorConfig(std::string& output)
	{
		output.clear();

		__try
		{
			const HMODULE module = getCurrentModuleHandle();
			if (module == nullptr)
				return false;

			HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(kRoleColorConfigResourceId), RT_RCDATA);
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

			output.assign(
				reinterpret_cast<const char*>(data),
				reinterpret_cast<const char*>(data) + size);
			stripUtf8Bom(output);
			return true;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			return false;
		}
	}

	bool findRoleColorConfigPath(const std::string& preferredPath, std::string& outPath)
	{
		outPath.clear();

		std::vector<std::string> candidates;
		auto appendDefaultConfigCandidates = [&candidates](const std::string& directory)
		{
			if (directory.empty())
				return;

			candidates.emplace_back(directory + "\\RoleColorConfig.ini");
			candidates.emplace_back(directory + "\\ClientModding\\RoleColorConfig.ini");
		};

		if (!preferredPath.empty())
			candidates.push_back(preferredPath);

		char modulePath[MAX_PATH] = {};
		const HMODULE module = getCurrentModuleHandle();
		if (module != nullptr && GetModuleFileNameA(module, modulePath, MAX_PATH) != 0)
		{
			char* slash = std::strrchr(modulePath, '\\');
			if (slash != nullptr)
				*slash = '\0';

			const std::string moduleDirectory = modulePath;
			appendDefaultConfigCandidates(moduleDirectory);
			appendDefaultConfigCandidates(getParentDirectory(moduleDirectory));
			appendDefaultConfigCandidates(getParentDirectory(getParentDirectory(moduleDirectory)));
		}

		char cwd[MAX_PATH] = {};
		if (GetCurrentDirectoryA(MAX_PATH, cwd) != 0)
			appendDefaultConfigCandidates(cwd);

		for (const auto& candidate : candidates)
		{
			if (GetFileAttributesA(candidate.c_str()) == INVALID_FILE_ATTRIBUTES)
				continue;

			outPath = candidate;
			return true;
		}

		return false;
	}

	bool tryParseRoleValueToken(const std::string& token, uint16_t& outValue)
	{
		const std::string trimmed = trimAscii(token);
		if (trimmed.empty())
			return false;

		const bool isHex = trimmed.size() > 2 &&
			trimmed[0] == '0' &&
			(trimmed[1] == 'x' || trimmed[1] == 'X');

		char* endPtr = nullptr;
		const unsigned long value = std::strtoul(trimmed.c_str(), &endPtr, isHex ? 16 : 10);
		if (endPtr == trimmed.c_str() || *endPtr != '\0' || value > 0xFFFFUL)
			return false;

		outValue = static_cast<uint16_t>(value);
		return true;
	}

	bool tryParseColorToken(const std::string& token, uint32_t& outColor)
	{
		static const std::unordered_map<std::string, uint32_t> namedColors = {
			{"black", packTextColorArgb(0x00, 0x00, 0x00)},
			{"white", packTextColorArgb(0xFF, 0xFF, 0xFF)},
			{"red", packTextColorArgb(0xFF, 0x00, 0x00)},
			{"green", packTextColorArgb(0x00, 0xFF, 0x00)},
			{"blue", packTextColorArgb(0x00, 0x00, 0xFF)},
			{"yellow", packTextColorArgb(0xFF, 0xFF, 0x00)},
			{"orange", packTextColorArgb(0xFF, 0xA5, 0x00)},
			{"purple", packTextColorArgb(0x80, 0x00, 0x80)},
			{"pink", packTextColorArgb(0xFF, 0xC0, 0xCB)},
			{"cyan", packTextColorArgb(0x00, 0xFF, 0xFF)},
			{"gold", packTextColorArgb(0xFF, 0xD7, 0x00)},
			{"gray", packTextColorArgb(0x80, 0x80, 0x80)},
			{"grey", packTextColorArgb(0x80, 0x80, 0x80)},
			{"magenta", packTextColorArgb(0xFF, 0x00, 0xFF)}
		};

		std::string value = trimAscii(token);
		if (value.empty())
			return false;

		const std::string lowered = toLowerAscii(value);
		const auto namedIt = namedColors.find(lowered);
		if (namedIt != namedColors.end())
		{
			outColor = namedIt->second;
			return true;
		}

		if (value[0] == '#')
			value.erase(0, 1);
		else if (value.size() > 2 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X'))
			value.erase(0, 2);

		if (value.size() != 6 && value.size() != 8)
			return false;

		char* endPtr = nullptr;
		const unsigned long parsed = std::strtoul(value.c_str(), &endPtr, 16);
		if (endPtr == value.c_str() || *endPtr != '\0')
			return false;

		if (value.size() == 6)
		{
			const uint8_t red = static_cast<uint8_t>((parsed >> 16) & 0xFFu);
			const uint8_t green = static_cast<uint8_t>((parsed >> 8) & 0xFFu);
			const uint8_t blue = static_cast<uint8_t>(parsed & 0xFFu);
			outColor = packTextColorArgb(red, green, blue);
		}
		else
		{
			const uint8_t alpha = static_cast<uint8_t>((parsed >> 24) & 0xFFu);
			const uint8_t red = static_cast<uint8_t>((parsed >> 16) & 0xFFu);
			const uint8_t green = static_cast<uint8_t>((parsed >> 8) & 0xFFu);
			const uint8_t blue = static_cast<uint8_t>(parsed & 0xFFu);
			outColor = packTextColorArgb(red, green, blue, alpha);
		}

		return true;
	}

	bool tryResolveRoleToken(
		const std::string& token,
		const std::unordered_map<std::string, uint16_t>& roleAliases,
		uint16_t& outRole)
	{
		if (tryParseRoleValueToken(token, outRole))
			return true;

		const auto aliasIt = roleAliases.find(toLowerAscii(trimAscii(token)));
		if (aliasIt == roleAliases.end())
			return false;

		outRole = aliasIt->second;
		return true;
	}

	std::wstring ansiToWide(const std::string& value)
	{
		if (value.empty())
			return {};

		const int required = MultiByteToWideChar(
			CP_ACP,
			0,
			value.data(),
			static_cast<int>(value.size()),
			nullptr,
			0);
		if (required <= 0)
			return {};

		std::wstring result(static_cast<size_t>(required), L'\0');
		if (MultiByteToWideChar(
			CP_ACP,
			0,
			value.data(),
			static_cast<int>(value.size()),
			result.data(),
			required) != required)
		{
			return {};
		}

		return result;
	}

	bool tryReadPlayerNameAnsiRaw(
		const uint32_t playerObject,
		const char*& outNamePtr,
		int& outByteLength) noexcept
	{
		outNamePtr = nullptr;
		outByteLength = 0;

		__try
		{
			const char* const ansiName =
				*reinterpret_cast<char* const*>(playerObject + kPlayerNameAnsiOffset);
			if (ansiName == nullptr)
				return false;

			const int byteLength = *reinterpret_cast<const int*>(ansiName - 4);
			if (byteLength < 0 || byteLength > 512)
				return false;

			outNamePtr = ansiName;
			outByteLength = byteLength;
			return true;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			return false;
		}
	}

	bool tryReadPlayerNameWide(const uint32_t playerObject, std::wstring& outName) noexcept
	{
		outName.clear();

		const char* ansiName = nullptr;
		int byteLength = 0;
		if (!tryReadPlayerNameAnsiRaw(playerObject, ansiName, byteLength))
			return false;

		outName = ansiToWide(std::string(ansiName, ansiName + byteLength));
		return !outName.empty();
	}

	bool parseRoleColorConfigText(
		const std::string& text,
		RoleColorMap& outColors,
		RolePrefixMap& outPrefixes)
	{
		outColors.clear();
		outPrefixes.clear();

		std::unordered_map<std::string, uint16_t> roleAliases;
		std::vector<PendingColorEntry> pendingColors;
		std::vector<PendingPrefixEntry> pendingPrefixes;

		std::istringstream stream(text);
		std::string line;
		std::string section;

		while (std::getline(stream, line))
		{
			if (!line.empty() && line.back() == '\r')
				line.pop_back();

			line = trimAscii(line);
			if (line.empty() || line[0] == ';' || line[0] == '#')
				continue;

			if (line.front() == '[' && line.back() == ']')
			{
				section = toLowerAscii(trimAscii(line.substr(1, line.size() - 2)));
				continue;
			}

			const size_t eq = line.find('=');
			if (eq == std::string::npos)
				continue;

			std::string key = trimAscii(line.substr(0, eq));
			std::string value = trimAscii(line.substr(eq + 1));
			const size_t commentPos = value.find(';');
			if (commentPos != std::string::npos)
				value = trimAscii(value.substr(0, commentPos));

			if (key.empty() || value.empty())
				continue;

			key = toLowerAscii(key);

			if (section == "roleids")
			{
				uint16_t roleValue = 0;
				if (tryParseRoleValueToken(value, roleValue))
					roleAliases[key] = roleValue;
				continue;
			}

			if (section == "rolecolors")
				pendingColors.push_back({ key, value });
			else if (section == "roleprefixes")
				pendingPrefixes.push_back({ key, value });
		}

		for (const auto& entry : pendingColors)
		{
			uint16_t roleValue = 0;
			uint32_t colorValue = 0;
			if (!tryResolveRoleToken(entry.roleToken, roleAliases, roleValue))
				continue;
			if (!tryParseColorToken(entry.colorToken, colorValue))
				continue;

			outColors[roleValue] = colorValue;
		}

		for (const auto& entry : pendingPrefixes)
		{
			uint16_t roleValue = 0;
			if (!tryResolveRoleToken(entry.roleToken, roleAliases, roleValue))
				continue;

			outPrefixes[roleValue] = entry.prefixToken;
		}

		return true;
	}

	bool loadRoleDisplayConfig(
		const std::string& preferredPath,
		RoleColorMap& outColors,
		RolePrefixMap& outPrefixes,
		std::string& outSourcePath)
	{
		outColors.clear();
		outPrefixes.clear();
		outSourcePath.clear();

		std::string configPath;
		std::string rawConfig;
		if (findRoleColorConfigPath(preferredPath, configPath) &&
			readTextFileUtf8OrAnsi(configPath, rawConfig) &&
			parseRoleColorConfigText(rawConfig, outColors, outPrefixes))
		{
			outSourcePath = configPath;
			return true;
		}

		rawConfig.clear();
		if (loadEmbeddedRoleColorConfig(rawConfig) &&
			parseRoleColorConfigText(rawConfig, outColors, outPrefixes))
		{
			outSourcePath = "<embedded RoleColorConfig.ini>";
			return true;
		}

		return false;
	}

	void applyDefaultRoleColorOverrides(RoleColorMap& colors)
	{
		colors.emplace(2u, packTextColorArgb(0xC0, 0x00, 0xFF));
		colors.emplace(8u, packTextColorArgb(0xFF, 0xA5, 0x00));
		colors.emplace(10u, packTextColorArgb(0xFF, 0x40, 0x40));
	}

	bool tryGetRolePrefixOverride(
		const uint16_t rawRole,
		uint16_t& outMatchedRole,
		std::string& outPrefix) noexcept
	{
		const uint16_t candidates[] = {
			rawRole,
			static_cast<uint16_t>(rawRole & ~0x0004u),
			static_cast<uint16_t>(rawRole & ~0x0001u),
			static_cast<uint16_t>(rawRole & ~0x0005u)
		};

		for (uint16_t candidate : candidates)
		{
			const auto it = gRolePrefixOverrides.find(candidate);
			if (it == gRolePrefixOverrides.end())
				continue;

			outMatchedRole = candidate;
			outPrefix = it->second;
			return true;
		}

		return false;
	}

	bool tryGetRoleColorOverride(uint16_t rawRole, uint16_t& outMatchedRole, uint32_t& outColor) noexcept
	{
		const uint16_t candidates[] = {
			rawRole,
			static_cast<uint16_t>(rawRole & ~0x0004u),
			static_cast<uint16_t>(rawRole & ~0x0001u),
			static_cast<uint16_t>(rawRole & ~0x0005u)
		};

		for (uint16_t candidate : candidates)
		{
			const auto it = gRoleColorOverrides.find(candidate);
			if (it == gRoleColorOverrides.end())
				continue;

			outMatchedRole = candidate;
			outColor = it->second;
			return true;
		}

		return false;
	}

	void beginWorldOverlayTransform(const uintptr_t exeBase) noexcept
	{
		const uintptr_t fn = exeBase + kFnBeginTransformRva;
		__asm
		{
			mov eax, fn
			call eax
		}
	}

	void pushWorldOverlayTransform(const uintptr_t exeBase, const float x, const float y) noexcept
	{
		const uintptr_t fn = exeBase + kFnPushTransformRva;
		__asm
		{
			push 0
			push dword ptr [y]
			push dword ptr [x]
			mov eax, fn
			call eax
		}
	}

	void endWorldOverlayTransform(const uintptr_t exeBase) noexcept
	{
		const uintptr_t fn = exeBase + kFnEndTransformRva;
		__asm
		{
			mov eax, fn
			call eax
		}
	}

	uint32_t packWorldOverlayPoint(const uintptr_t exeBase, const int16_t x, const int16_t y) noexcept
	{
		const uintptr_t fn = exeBase + kFnPackPointRva;
		uint32_t packedPoint = 0;
		__asm
		{
			movsx eax, x
			movsx edx, y
			mov ecx, fn
			call ecx
			mov packedPoint, eax
		}
		return packedPoint;
	}

	const IconDimensions* getLoadedIconDimensions(void* const iconObject) noexcept
	{
		if (iconObject == nullptr)
			return nullptr;

		const IconDimensions* dimensions = nullptr;
		__asm
		{
			push esi
			mov eax, iconObject
			xor ecx, ecx
			xor edx, edx
			mov esi, [eax]
			call dword ptr [esi + 0x28]
			mov dimensions, eax
			pop esi
		}
		return dimensions;
	}

	void drawLoadedIconUnscaled(void* const iconObject, const uint32_t packedPoint) noexcept
	{
		if (iconObject == nullptr)
			return;

		__asm
		{
			push edi
			mov eax, iconObject
			mov edx, packedPoint
			mov cl, 0xFF
			mov edi, [eax]
			call dword ptr [edi + 0x14]
			pop edi
		}
	}

	void drawLoadedIconScaled(
		const uintptr_t exeBase,
		void* const iconObject,
		const uint32_t packedPoint,
		const float scaleX,
		const float scaleY) noexcept
	{
		if (iconObject == nullptr)
			return;

		const uintptr_t fn = exeBase + kFnDrawScaledIconRva;
		uint32_t transform[2] = {
			*reinterpret_cast<const uint32_t*>(&scaleX),
			*reinterpret_cast<const uint32_t*>(&scaleY)
		};

		__asm
		{
			push ebx
			push 0xFF
			lea ecx, transform
			mov edx, packedPoint
			mov eax, iconObject
			mov ebx, fn
			call ebx
			pop ebx
		}
	}

	void drawLoadedNameplateIconScaled(
		const uintptr_t exeBase,
		void* const iconObject,
		const uint32_t packedPoint,
		const float scaleX,
		const float scaleY) noexcept
	{
		if (iconObject == nullptr)
			return;

		const uintptr_t buildTransformFn = exeBase + kFnBuildScaledIconTransformRva;
		const uintptr_t drawFn = exeBase + kFnDrawScaledNameplateIconRva;
		uint8_t transform[0x3C] = {};
		const uint32_t scaleXBits = *reinterpret_cast<const uint32_t*>(&scaleX);
		const uint32_t scaleYBits = *reinterpret_cast<const uint32_t*>(&scaleY);

		__asm
		{
			push ebx
			push 0xFF
			push packedPoint
			sub esp, 4
			mov eax, scaleXBits
			mov [esp], eax
			sub esp, 4
			mov eax, scaleYBits
			mov [esp], eax
			lea eax, transform
			mov ebx, buildTransformFn
			call ebx
			lea ecx, transform
			mov eax, iconObject
			pop edx
			mov ebx, drawFn
			call ebx
			pop ebx
		}
	}

	void setupLoadedIconSheet(
		const uintptr_t exeBase,
		void* const iconObject,
		const uint32_t iconSheet) noexcept
	{
		const uintptr_t fn = exeBase + kFnSetupIconSheetRva;
		__asm
		{
			mov eax, iconObject
			mov edx, iconSheet
			mov ecx, fn
			call ecx
		}
	}

	bool isLocalPlayerObject(const uint32_t playerObject) noexcept
	{
		if (playerObject == 0)
			return false;

		const TPlayerObjManager* const playerObjManager = TPlayerObjManager::getNtInstance();
		if (playerObjManager == nullptr)
			return false;

		return reinterpret_cast<uintptr_t>(playerObjManager->getMapPlayerObj()) ==
			static_cast<uintptr_t>(playerObject);
	}

	bool shouldUseArkRankIcon(const uint32_t playerObject) noexcept
	{
		return gArkRankNumber.load(std::memory_order_relaxed) >= 0 &&
			isLocalPlayerObject(playerObject);
	}

	uint16_t tryResolveReputationIconIdForRank(
		const uintptr_t exeBase,
		const int32_t reputationRank) noexcept
	{
		const uintptr_t tablePtr =
			*reinterpret_cast<const uintptr_t*>(exeBase + kReputationIconTablePtrRva);
		if (tablePtr == 0)
			return 0;

		int32_t index = reputationRank;
		if (reputationRank < 0)
		{
			const uintptr_t negativeBasePtr =
				*reinterpret_cast<const uintptr_t*>(exeBase + kNegativeReputationBasePtrRva);
			if (negativeBasePtr == 0)
				return 0;

			const int32_t negativeBase = *reinterpret_cast<const int32_t*>(negativeBasePtr);
			index = negativeBase - reputationRank;
		}

		if (index < 0)
			return 0;

		return *reinterpret_cast<const uint16_t*>(
			tablePtr + static_cast<uint32_t>(index) * 4u);
	}

	uint16_t tryResolveRuntimeTableIconId(
		const uintptr_t exeBase,
		const uintptr_t tablePtrRva,
		const uint32_t oneBasedIndex) noexcept
	{
		if (oneBasedIndex == 0)
			return 0;

		const uintptr_t tablePtr =
			*reinterpret_cast<const uintptr_t*>(exeBase + tablePtrRva);
		if (tablePtr == 0)
			return 0;

		return *reinterpret_cast<const uint16_t*>(
			tablePtr + (oneBasedIndex - 1u) * 4u);
	}

	uint16_t tryResolveArkRankIconId(
		const uintptr_t exeBase,
		const int32_t rank) noexcept
	{
		// Fill this switch with your packet-rank -> imageId mapping.
		// Returning 0 hides the ark icon for that rank.
		// Ghidra shows this hook site normally uses 4 stock icon ids from
		// PTR_DAT_00789B20, so those are safe examples if you need a real image.
		switch (rank)
		{
		case 1:  // BEGINNER_1
		case 2:  // BEGINNER_2
		case 3:  // BEGINNER_3
		case 4:  // GREEN_TRAINEE
		case 5:  // BLUE_TRAINEE
		case 6:  // RED_TRAINEE
		case 7:  // GREEN_EXPERIENCED
		case 8:  // BLUE_EXPERIENCED
		case 9:  // RED_EXPERIENCED
		case 10: // GREEN_BATTLE_SOLDIER
		case 11: // BLUE_BATTLE_SOLDIER
		case 12: // RED_BATTLE_SOLDIER
		case 13: // GREEN_EXPERT
		case 15: // RED_EXPERT
		case 16: // GREEN_LEADER
		case 17: // BLUE_LEADER
		case 18: // RED_LEADER
		case 19: // GREEN_MASTER
		case 20: // BLUE_MASTER
		case 21: // RED_MASTER
		case 22: // GREEN_NOS
		case 23: // BLUE_NOS
		case 24: // RED_NOS
		case 25: // GREEN_ELITE
		case 26: // BLUE_ELITE
		case 27: // RED_ELITE
		case 28: // SECOND_LEGEND
		case 29: // FIRST_LEGEND
		case 30: // ANCIENT_HERO
		case 31: // MYSTERIOUS_HERO
		case 32: // LEGENDARY_HERO
			break;
		case 14: // BLUE_EXPERT
			return tryResolveRuntimeTableIconId(
				exeBase,
				kNativeExtraLeftIconTablePtrRva,
				1);
		default:
			break;
		}

		return 0;
	}

	bool tryDrawArkRankIcon(
		const uint32_t layoutPointer,
		const uint32_t playerObject) noexcept
	{
		const int32_t rank = gArkRankNumber.load(std::memory_order_relaxed);
		if (rank < 0 || !isLocalPlayerObject(playerObject))
			return false;

		if (layoutPointer == 0)
			return false;

		const uintptr_t exeBase = reinterpret_cast<uintptr_t>(getExeModuleHandle());
		if (exeBase == 0)
			return false;

		const uint16_t customIconId = tryResolveArkRankIconId(exeBase, rank);
		if (customIconId == 0)
			return false;

		const uint16_t layoutWidth =
			*reinterpret_cast<const uint16_t*>(layoutPointer + 0x12);
		const uint16_t layoutHeight =
			*reinterpret_cast<const uint16_t*>(layoutPointer + 0x14);

		if (layoutWidth == 0 || layoutHeight == 0)
			return false;

		const uintptr_t rendererStorage = *reinterpret_cast<const uintptr_t*>(
			exeBase + kVisibleReputationIconRendererPtrRva);
		if (rendererStorage == 0)
			return false;

		void* const iconObject = *reinterpret_cast<void* const*>(rendererStorage);
		if (iconObject == nullptr)
			return false;

		auto* const currentImageId = reinterpret_cast<uint16_t*>(
			reinterpret_cast<uintptr_t>(iconObject) + kLoadedIconImageIdOffset);
		const uint16_t originalImageId = *currentImageId;
		*currentImageId = customIconId;

		const uint32_t iconSheet =
			*reinterpret_cast<const uint32_t*>(exeBase + kReputationIconSheetValueRva);
		if (iconSheet == 0)
		{
			*currentImageId = originalImageId;
			return false;
		}

		setupLoadedIconSheet(exeBase, iconObject, iconSheet);

		const int16_t centerX = static_cast<int16_t>(
			static_cast<int>(layoutWidth) / 2 -
			(static_cast<int>(layoutWidth) + kExtraLeftNameplateIconGapPixels));
		const int16_t centerY = static_cast<int16_t>(static_cast<int>(layoutHeight) / 2);
		const uint32_t packedPoint = packWorldOverlayPoint(exeBase, centerX, centerY);

		const IconDimensions* const dimensions = getLoadedIconDimensions(iconObject);
		if (dimensions == nullptr || dimensions->width == 0 || dimensions->height == 0)
		{
			*currentImageId = originalImageId;
			return false;
		}

		const float scaleX =
			static_cast<float>(layoutWidth) / static_cast<float>(dimensions->width);
		const float scaleY =
			static_cast<float>(layoutHeight) / static_cast<float>(dimensions->height);
		drawLoadedNameplateIconScaled(
			exeBase,
			iconObject,
			packedPoint,
			scaleX,
			scaleY);

		*currentImageId = originalImageId;
		return true;
	}

	uint16_t tryResolveReputationIconId(
		const uintptr_t exeBase,
		const uint32_t playerObject) noexcept
	{
		if (playerObject == 0)
			return 0;

		const int32_t reputationRank =
			*reinterpret_cast<const int32_t*>(playerObject + kPlayerReputationRankOffset);
		return tryResolveReputationIconIdForRank(exeBase, reputationRank);
	}

	void __stdcall drawExtraLeftReputationIcon(
		const uint32_t layoutPointer,
		const uint32_t playerObject) noexcept
	{
		if (layoutPointer == 0)
			return;

		if (shouldUseArkRankIcon(playerObject))
		{
			tryDrawArkRankIcon(layoutPointer, playerObject);
			return;
		}

		const uintptr_t exeBase = reinterpret_cast<uintptr_t>(getExeModuleHandle());
		if (exeBase == 0)
			return;

		const uint16_t layoutWidth =
			*reinterpret_cast<const uint16_t*>(layoutPointer + 0x12);
		const uint16_t layoutHeight =
			*reinterpret_cast<const uint16_t*>(layoutPointer + 0x14);
		const uint16_t layoutTop =
			*reinterpret_cast<const uint16_t*>(layoutPointer + 0x0E);

		if (layoutWidth == 0 || layoutHeight == 0)
			return;

		const uintptr_t rendererStorage = *reinterpret_cast<const uintptr_t*>(
			exeBase + kVisibleReputationIconRendererPtrRva);
		if (rendererStorage == 0)
			return;

		void* const iconObject = *reinterpret_cast<void* const*>(rendererStorage);
		if (iconObject == nullptr)
			return;

		const int16_t centerX = static_cast<int16_t>(
			static_cast<int>(layoutWidth) / 2 -
			(static_cast<int>(layoutWidth) + kExtraLeftNameplateIconGapPixels));
		const int16_t centerY = static_cast<int16_t>(static_cast<int>(layoutHeight) / 2);
		const uint32_t packedPoint = packWorldOverlayPoint(exeBase, centerX, centerY);

		if (!gLoggedExtraReputationIconDraw)
		{
			gLoggedExtraReputationIconDraw = true;
			Logger::Log(
				"Extra reputation icon draw renderer=%p rep-layer width=%u height=%u top=%u",
				iconObject,
				static_cast<unsigned int>(layoutWidth),
				static_cast<unsigned int>(layoutHeight),
				static_cast<unsigned int>(layoutTop));
		}

		const IconDimensions* const dimensions = getLoadedIconDimensions(iconObject);
		if (dimensions != nullptr && dimensions->width != 0 && dimensions->height != 0)
		{
			const float scaleX =
				static_cast<float>(layoutWidth) / static_cast<float>(dimensions->width);
			const float scaleY =
				static_cast<float>(layoutHeight) / static_cast<float>(dimensions->height);
			drawLoadedNameplateIconScaled(
				exeBase,
				iconObject,
				packedPoint,
				scaleX,
				scaleY);
		}
		else
		{
			drawLoadedIconUnscaled(iconObject, packedPoint);
		}
	}

	void __stdcall applyPlayerNameDisplayOverride(
		const uint32_t frameBase,
		const uint32_t playerObject) noexcept
	{
		if (frameBase == 0 || playerObject == 0)
			return;

		const uint16_t rawRole =
			*reinterpret_cast<const uint16_t*>(playerObject + kPlayerVisualRoleOffset);

		uint16_t matchedColorRole = 0;
		uint32_t overrideColor = 0;
		if (tryGetRoleColorOverride(rawRole, matchedColorRole, overrideColor))
		{
			const uint32_t originalColor =
				*reinterpret_cast<uint32_t*>(frameBase + kDrawColorLocalOffset);
			if (gLoggedAppliedColorRoles.emplace(rawRole).second)
			{
				Logger::Log(
					"Role color override rawRole=%u matchedRole=%u old=%08X new=%08X",
					static_cast<unsigned int>(rawRole),
					static_cast<unsigned int>(matchedColorRole),
					static_cast<unsigned int>(originalColor),
					static_cast<unsigned int>(overrideColor));
			}

			*reinterpret_cast<uint32_t*>(frameBase + kDrawColorLocalOffset) = overrideColor;
		}

		if (!gRolePrefixOverrides.empty())
		{
			uint16_t matchedPrefixRole = 0;
			std::string configuredPrefix;
			if (tryGetRolePrefixOverride(rawRole, matchedPrefixRole, configuredPrefix))
			{
				std::wstring playerName;
				if (tryReadPlayerNameWide(playerObject, playerName))
				{
					const std::wstring prefixWide = ansiToWide(configuredPrefix);
					const std::wstring displayText = prefixWide + playerName;
					BSTR replacement = SysAllocStringLen(
						displayText.data(),
						static_cast<UINT>(displayText.size()));
					if (replacement != nullptr)
					{
						BSTR* const textSlot =
							reinterpret_cast<BSTR*>(frameBase + kDrawTextLocalOffset);
						BSTR const oldText = *textSlot;
						*textSlot = replacement;
						if (oldText != nullptr)
							SysFreeString(oldText);

						if (gLoggedAppliedPrefixRoles.emplace(rawRole).second)
						{
							Logger::Log(
								"Role prefix override rawRole=%u matchedRole=%u prefix=%s",
								static_cast<unsigned int>(rawRole),
								static_cast<unsigned int>(matchedPrefixRole),
								configuredPrefix.c_str());
						}
					}
				}
			}
		}
	}

	void __declspec(naked) onPlayerNameDrawSetup() noexcept
	{
		__asm
		{
			// Trampoline layout on entry:
			// [esp + 0x00] = return address to trampoline
			// [esp + 0x04] = EFLAGS (PUSHFD)
			// [esp + 0x08] = EDI
			// [esp + 0x0C] = ESI
			// [esp + 0x10] = original EBP
			// [esp + 0x14] = original ESP
			// [esp + 0x18] = original EBX
			mov eax, [esp + 0x10]
			mov edx, [esp + 0x18]
			push edx
			push eax
			call applyPlayerNameDisplayOverride
			ret
		}
	}

	void __declspec(naked) onPlayerReputationIconPostDraw() noexcept
	{
		__asm
		{
			// Trampoline layout on entry:
			// [esp + 0x0C] = original ESI (layout)
			// [esp + 0x18] = original EBX (player object)
			mov eax, [esp + 0x18]
			push eax
			mov eax, [esp + 0x10]
			push eax
			call drawExtraLeftReputationIcon
			ret
		}
	}
}

void RoleColorManager::SetArkRank(int rank) noexcept
{
	gArkRankNumber.store(rank, std::memory_order_relaxed);
	Logger::Log("Ark icon rank set to %d", rank);
}

void RoleColorManager::ClearArkRank() noexcept
{
	gArkRankNumber.store(-1, std::memory_order_relaxed);
	Logger::Log("Ark icon rank cleared");
}

RoleColorManager::RoleColorManager(const RoleColorManagerConfig& Config) noexcept
	: Manager(Config, "RoleColorManager")
{}

RoleColorManager::~RoleColorManager() noexcept
{
	if (playerNameDrawHook != nullptr)
	{
		delete playerNameDrawHook;
		playerNameDrawHook = nullptr;
	}

	if (playerReputationIconDrawHook != nullptr)
	{
		delete playerReputationIconDrawHook;
		playerReputationIconDrawHook = nullptr;
	}
}

bool RoleColorManager::initialize() noexcept
{
	if (!config.Activated)
	{
		Logger::Log("Not activated");
		return true;
	}

	gRoleColorOverrides.clear();
	gRolePrefixOverrides.clear();
	gLoggedAppliedColorRoles.clear();
	gLoggedAppliedPrefixRoles.clear();
	gLoggedExtraReputationIconDraw = false;

	RoleColorMap fileOverrides;
	RolePrefixMap filePrefixes;
	std::string configSource;
	if (loadRoleDisplayConfig(config.ConfigPath, fileOverrides, filePrefixes, configSource))
	{
		gRoleColorOverrides = fileOverrides;
		gRolePrefixOverrides = filePrefixes;
		Logger::Log("Loaded role color config from %s", configSource.c_str());
	}
	else
	{
		applyDefaultRoleColorOverrides(gRoleColorOverrides);
		Logger::Log("Role color config not found, using built-in defaults and inline overrides");
	}

	for (const auto& entry : config.AdditionalRoleColors)
		gRoleColorOverrides[entry.first] = entry.second;
	for (const auto& entry : config.AdditionalRolePrefixes)
		gRolePrefixOverrides[entry.first] = entry.second;

	const uintptr_t hookAddress = AddressBook::Get().GetRaw(AddressId::Hook_PlayerNameColorDrawSetup);
	uintptr_t resolvedHookAddress = hookAddress;
	if (resolvedHookAddress == 0)
	{
		const uintptr_t exeBase = reinterpret_cast<uintptr_t>(getExeModuleHandle());
		if (exeBase != 0)
		{
			resolvedHookAddress = exeBase + kPlayerNameColorDrawSetupRva;
			Logger::Log("Falling back to PlayerNameColorDrawSetup RVA at %p",
				reinterpret_cast<void*>(resolvedHookAddress));
		}
	}

	if (resolvedHookAddress == 0)
	{
		Logger::Error("Failed resolving player name draw hook; role color overrides disabled");
		return true;
	}

	// Hook after the PUSH so the trampoline only replays register loads.
	// Copying the following relative CALL into the trampoline corrupts the render path.
	playerNameDrawHook = new TrampolineHook(reinterpret_cast<void*>(resolvedHookAddress), onPlayerNameDrawSetup, 9);

	uintptr_t resolvedReputationHookAddress = 0;
	if (resolvedHookAddress > kNameDrawHookDeltaFromRepIconHook)
	{
		resolvedReputationHookAddress = resolvedHookAddress - kNameDrawHookDeltaFromRepIconHook;
	}
	else
	{
		const uintptr_t exeBase = reinterpret_cast<uintptr_t>(getExeModuleHandle());
		if (exeBase != 0)
		{
			resolvedReputationHookAddress = exeBase + kPlayerReputationIconDrawSetupRva;
			Logger::Log("Falling back to PlayerReputationIconPostDraw RVA at %p",
				reinterpret_cast<void*>(resolvedReputationHookAddress));
		}
	}

	if (resolvedReputationHookAddress == 0)
	{
		Logger::Error("Failed resolving reputation icon post-draw hook; extra left icon disabled");
	}
	else
	{
		// 0x579970 is safe through the indirect size-query CALL at 0x57997D.
		// Using 17 bytes splits the following `mov edi, eax` (8B F8) and corrupts
		// the rest of the nameplate renderer.
		playerReputationIconDrawHook = new TrampolineHook(
			reinterpret_cast<void*>(resolvedReputationHookAddress),
			onPlayerReputationIconPostDraw,
			16);
		Logger::Log("Installed extra reputation icon hook at %p",
			reinterpret_cast<void*>(resolvedReputationHookAddress));
	}

	Logger::Log("Installed role display hook at %p with %u color override(s) and %u prefix override(s)",
		reinterpret_cast<void*>(resolvedHookAddress),
		static_cast<unsigned int>(gRoleColorOverrides.size()),
		static_cast<unsigned int>(gRolePrefixOverrides.size()));
	Logger::Success("Successfully initialized");
	return true;
}

bool RoleColorManager::unload() noexcept
{
	if (playerNameDrawHook != nullptr)
	{
		delete playerNameDrawHook;
		playerNameDrawHook = nullptr;
	}

	if (playerReputationIconDrawHook != nullptr)
	{
		delete playerReputationIconDrawHook;
		playerReputationIconDrawHook = nullptr;
	}

	gRoleColorOverrides.clear();
	gRolePrefixOverrides.clear();
	gLoggedAppliedColorRoles.clear();
	gLoggedAppliedPrefixRoles.clear();
	gLoggedExtraReputationIconDraw = false;
	return true;
}

void RoleColorManager::tick() noexcept
{}
