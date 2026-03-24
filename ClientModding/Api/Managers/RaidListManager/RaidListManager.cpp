#include "RaidListManager.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <Windows.h>

#include "../../DelphiClasses/TEWLabel.h"
#include "../../../MemoryHelper/Patch.h"
#include "../../../Utils/Join.h"
#include "../../../Utils/Split.h"
#include "../../../Utils/ToNumber.h"

namespace
{
	constexpr uintptr_t kStandardRaidListWindowGlobalRva = 0x3880e4u;
	constexpr uintptr_t kFamilyRaidListWindowGlobalRva = 0x38a20cu;
	constexpr uintptr_t kVariantRaidListWindowGlobalRva = 0x388ae8u;
	constexpr uintptr_t kRaidPublishListStateGlobalRva = 0x38b318u;
	constexpr uintptr_t kRaidPublishListWindowGlobalRva = 0x38b4dcu;
	constexpr uintptr_t kRaidPublishTitleCopyFunctionRva = 0x38d4u;
	constexpr uintptr_t kRaidPublishTitleCopyExistingCallsiteRva = 0x1b1e5bu;
	constexpr uintptr_t kRaidPublishTitleCopyAppendCallsiteRva = 0x1b1f8cu;
	constexpr uintptr_t kRaidPublishSetTextFunctionRva = 0x5ae8u;
	constexpr uintptr_t kRaidPublishAnsiSetTextFunctionRva = 0x5af4u;
	constexpr uintptr_t kRaidPublishSetTextTailFunctionRva = 0x59acu;
	constexpr uintptr_t kRaidPublishRenderVisibleCallsiteRva = 0x1b20a1u;
	constexpr uintptr_t kRaidPublishRenderSelectedCallsiteRva = 0x1b2337u;
	constexpr uintptr_t kRaidPublishTitleOffset = 0x10cu;
	constexpr uintptr_t kRaidPublishEntryKeyOffset = 0x140u;
	constexpr uintptr_t kRaidPublishEntryStride = 0x48u;
	constexpr std::size_t kRaidPublishTitleCapacity = 0x32u;
	constexpr uintptr_t kRaidPublishRowTitleLabelOffset = 0xf8u;
	constexpr uintptr_t kRaidPublishRowLabelStride = 0x18u;
	constexpr std::size_t kRaidPublishVisibleRowCount = 10;
	constexpr std::size_t kRaidPublishMaxEntryCount = 0x32u;

	RaidListManager* gActiveRaidListManager = nullptr;
	uintptr_t gRaidPublishTitleCopyFunction = 0;
	uintptr_t gRaidPublishSetTextFunction = 0;
	uintptr_t gRaidPublishAnsiSetTextFunction = 0;
	uintptr_t gRaidPublishSetTextTailFunction = 0;
	bool gRaidPublishTitleHooksInstalled = false;
	bool gRaidPublishSetTextWrapperHookInstalled = false;
	bool gRaidPublishAnsiSetTextWrapperHookInstalled = false;
	bool gRaidPublishRenderHooksInstalled = false;
	std::array<BYTE, 5> gRaidPublishTitleExistingCallBackup{};
	std::array<BYTE, 5> gRaidPublishTitleAppendCallBackup{};
	std::array<BYTE, 5> gRaidPublishSetTextFunctionBackup{};
	std::array<BYTE, 5> gRaidPublishAnsiSetTextFunctionBackup{};
	std::array<BYTE, 5> gRaidPublishRenderVisibleCallBackup{};
	std::array<BYTE, 5> gRaidPublishRenderSelectedCallBackup{};
	std::array<char, 256> gRaidPublishResolvedTextStorage{};
	const char* gRaidPublishResolvedTextPointer = nullptr;
	uint32_t gRaidPublishResolvedTextLength = 0;

	struct RaidListUiBinding
	{
		uintptr_t WindowGlobalRva{ 0 };
		int PrimaryLabelIndex{ -1 };
		std::optional<int> SecondaryLabelIndex;
	};

	[[nodiscard]] uintptr_t GetExeBase() noexcept;
	[[nodiscard]] uintptr_t ResolveRaidPublishState() noexcept;
	[[nodiscard]] bool IsReadableRange(const void* Address, std::size_t Size) noexcept;

	[[nodiscard]] std::string ToEntryToken(const RaidListEntry& Entry)
	{
		return std::to_string(Entry.MinLevel) + "." +
			std::to_string(Entry.MaxLevel) + "." +
			std::to_string(Entry.VisualPrimary) + "." +
			std::to_string(Entry.VisualSecondary) + "." +
			Entry.Name + "." +
			std::to_string(Entry.VisualTertiary) + "." +
			std::to_string(Entry.RaidId) + "." +
			std::to_string(Entry.MemberCount) + ".";
	}

	[[nodiscard]] std::string ToPublishEntryToken(const RaidPublishEntry& Entry)
	{
		return std::to_string(Entry.RaidType) + "." +
			std::to_string(Entry.MinLevel) + "." +
			std::to_string(Entry.MaxLevel) + "." +
			Entry.LeaderName + "." +
			std::to_string(Entry.LeaderLevel) + "." +
			std::to_string(Entry.LeaderMorph) + "." +
			std::to_string(Entry.LeaderClass) + "." +
			std::to_string(Entry.LeaderGender) + "." +
			std::to_string(Entry.MemberCount) + "." +
			std::to_string(Entry.LeaderHeroLevel);
	}

	[[nodiscard]] int ParseInt(const std::string& Value, int Fallback = 0) noexcept
	{
		auto parsed = ToNumber<int>(Value.c_str());
		return parsed.has_value() ? parsed.value() : Fallback;
	}

	[[nodiscard]] const char* ToHeaderEnumName(RaidListHeader Header) noexcept
	{
		switch (Header)
		{
		case RaidListHeader::Standard:
			return "RaidListHeader::Standard";
		case RaidListHeader::StandardHd:
			return "RaidListHeader::StandardHd";
		case RaidListHeader::Family:
			return "RaidListHeader::Family";
		case RaidListHeader::FamilyHd:
			return "RaidListHeader::FamilyHd";
		case RaidListHeader::Sky:
			return "RaidListHeader::Sky";
		case RaidListHeader::Variant:
			return "RaidListHeader::Variant";
		case RaidListHeader::SkyVariant:
			return "RaidListHeader::SkyVariant";
		default:
			return "RaidListHeader::Standard";
		}
	}

	[[nodiscard]] std::string EscapeCppString(const std::string& Value)
	{
		std::string escaped;
		escaped.reserve(Value.size() + 8);

		for (const unsigned char ch : Value)
		{
			switch (ch)
			{
			case '\\':
				escaped += "\\\\";
				break;
			case '"':
				escaped += "\\\"";
				break;
			case '\n':
				escaped += "\\n";
				break;
			case '\r':
				escaped += "\\r";
				break;
			case '\t':
				escaped += "\\t";
				break;
			default:
				escaped.push_back(static_cast<char>(ch));
				break;
			}
		}

		return escaped;
	}

	[[nodiscard]] std::string EscapeCppWString(std::wstring_view Value)
	{
		std::ostringstream escaped;

		for (const wchar_t ch : Value)
		{
			switch (ch)
			{
			case L'\\':
				escaped << "\\\\";
				break;
			case L'"':
				escaped << "\\\"";
				break;
			case L'\n':
				escaped << "\\n";
				break;
			case L'\r':
				escaped << "\\r";
				break;
			case L'\t':
				escaped << "\\t";
				break;
			default:
				if (ch >= 0x20 && ch <= 0x7e)
				{
					escaped << static_cast<char>(ch);
				}
				else
				{
					escaped << "\\u"
						<< std::uppercase
						<< std::hex
						<< std::setw(4)
						<< std::setfill('0')
						<< static_cast<unsigned int>(ch)
						<< std::nouppercase
						<< std::dec;
				}
				break;
			}
		}

		return escaped.str();
	}

	[[nodiscard]] wchar_t* StoreDelphiWideText(std::vector<uint8_t>& Storage, std::wstring_view Text)
	{
		const uint32_t byteLength = static_cast<uint32_t>(Text.size() * sizeof(wchar_t));
		Storage.resize(sizeof(uint32_t) * 2 + byteLength + sizeof(wchar_t));

		const uint32_t refCount = 1;
		std::memcpy(Storage.data(), &refCount, sizeof(refCount));
		std::memcpy(Storage.data() + sizeof(refCount), &byteLength, sizeof(byteLength));
		if (byteLength != 0)
			std::memcpy(Storage.data() + sizeof(uint32_t) * 2, Text.data(), byteLength);

		auto* text = reinterpret_cast<wchar_t*>(Storage.data() + sizeof(uint32_t) * 2);
		text[Text.size()] = L'\0';
		return text;
	}

	[[nodiscard]] std::optional<std::wstring> ReadLabelText(const TEWLabel* Label)
	{
		if (Label == nullptr || Label->getText() == nullptr)
			return std::nullopt;

		return std::wstring(Label->getText());
	}

	[[nodiscard]] std::string ReadShortAnsiText(const uint8_t* Buffer, std::size_t Capacity)
	{
		if (Buffer == nullptr || Capacity == 0)
			return {};

		const std::size_t length = (std::min)(static_cast<std::size_t>(Buffer[0]), Capacity);
		return std::string(reinterpret_cast<const char*>(Buffer + 1), length);
	}

	void WriteShortAnsiText(uint8_t* Buffer, std::size_t Capacity, const std::string& Text) noexcept
	{
		if (Buffer == nullptr || Capacity == 0)
			return;

		const std::size_t copyLength = (std::min)(Text.size(), Capacity);
		Buffer[0] = static_cast<uint8_t>(copyLength);
		if (copyLength != 0)
			std::memcpy(Buffer + 1, Text.data(), copyLength);
		std::memset(Buffer + 1 + copyLength, 0, Capacity - copyLength);
	}

	[[nodiscard]] std::optional<std::size_t> ResolvePublishRowIndexFromDestination(const uint8_t* Destination)
	{
		if (Destination == nullptr)
			return std::nullopt;

		const uintptr_t publishState = ResolveRaidPublishState();
		if (publishState == 0)
			return std::nullopt;

		const uintptr_t firstRowTitle = publishState + kRaidPublishTitleOffset;
		const uintptr_t destination = reinterpret_cast<uintptr_t>(Destination);
		if (destination < firstRowTitle)
			return std::nullopt;

		const uintptr_t relativeOffset = destination - firstRowTitle;
		if (relativeOffset % kRaidPublishEntryStride != 0)
			return std::nullopt;

		const std::size_t rowIndex = static_cast<std::size_t>(relativeOffset / kRaidPublishEntryStride);
		if (rowIndex >= kRaidPublishMaxEntryCount)
			return std::nullopt;

		return rowIndex;
	}

	[[nodiscard]] std::optional<std::size_t> ResolvePublishRowIndexFromTitleBuffer(const uint8_t* Buffer)
	{
		return ResolvePublishRowIndexFromDestination(Buffer);
	}

	[[nodiscard]] bool PatchRelativeCall(BYTE* CallSite, void* Target, std::array<BYTE, 5>& Backup)
	{
		if (CallSite == nullptr || Target == nullptr || *CallSite != 0xE8)
			return false;

		std::memcpy(Backup.data(), CallSite, Backup.size());

		BYTE patch[5]{ 0xE8 };
		const auto relativeAddress = static_cast<int32_t>(
			reinterpret_cast<intptr_t>(Target) -
			reinterpret_cast<intptr_t>(CallSite) -
			static_cast<intptr_t>(sizeof(patch)));
		std::memcpy(patch + 1, &relativeAddress, sizeof(relativeAddress));
		return Patch(CallSite, patch, sizeof(patch));
	}

	[[nodiscard]] bool PatchRelativeJump(BYTE* Address, void* Target, std::array<BYTE, 5>& Backup)
	{
		if (Address == nullptr || Target == nullptr)
			return false;

		std::memcpy(Backup.data(), Address, Backup.size());

		BYTE patch[5]{ 0xE9 };
		const auto relativeAddress = static_cast<int32_t>(
			reinterpret_cast<intptr_t>(Target) -
			reinterpret_cast<intptr_t>(Address) -
			static_cast<intptr_t>(sizeof(patch)));
		std::memcpy(patch + 1, &relativeAddress, sizeof(relativeAddress));
		return Patch(Address, patch, sizeof(patch));
	}

	void RestorePatchedCall(BYTE* CallSite, const std::array<BYTE, 5>& Backup)
	{
		if (CallSite == nullptr || Backup[0] == 0)
			return;

		Patch(CallSite, const_cast<BYTE*>(Backup.data()), static_cast<unsigned int>(Backup.size()));
	}

	void __stdcall BeforeRaidPublishTitleCopy(uint8_t* Destination, uint8_t* Source, uint32_t Capacity)
	{
		if (gActiveRaidListManager == nullptr || Source == nullptr || Capacity == 0)
			return;

		const std::string currentTitle = ReadShortAnsiText(Source, Capacity);
		if (currentTitle.empty())
			return;

		const auto overrideTitle = ResolveRaidPublishTitleOverrideForHook(*gActiveRaidListManager, Destination, currentTitle);
		if (!overrideTitle.has_value() || overrideTitle->empty() || overrideTitle.value() == currentTitle)
			return;

		Logger::Log(
			"Raid publish title pre-copy override: %s -> %s",
			currentTitle.c_str(),
			overrideTitle->c_str());
		WriteShortAnsiText(Source, Capacity, overrideTitle.value());
	}

	void __stdcall BeforeRaidPublishLabelSet(void* WidgetText, uint8_t* Source)
	{
		(void)WidgetText;

		if (gActiveRaidListManager == nullptr || Source == nullptr)
			return;

		const std::string currentTitle = ReadShortAnsiText(Source, kRaidPublishTitleCapacity);
		if (currentTitle.empty())
			return;

		const auto overrideTitle = ResolveRaidPublishTitleOverrideForHook(*gActiveRaidListManager, Source, currentTitle);
		if (!overrideTitle.has_value() || overrideTitle->empty() || overrideTitle.value() == currentTitle)
			return;

		Logger::Log(
			"Raid publish render override: %s -> %s",
			currentTitle.c_str(),
			overrideTitle->c_str());
		WriteShortAnsiText(Source, kRaidPublishTitleCapacity, overrideTitle.value());
	}

	void __stdcall PrepareRaidPublishShortText(void* WidgetText, uint8_t* Source)
	{
		(void)WidgetText;

		gRaidPublishResolvedTextPointer = nullptr;
		gRaidPublishResolvedTextLength = 0;

		if (Source == nullptr)
			return;

		const std::size_t currentLength = std::min<std::size_t>(Source[0], kRaidPublishTitleCapacity);
		gRaidPublishResolvedTextPointer = reinterpret_cast<const char*>(Source + 1);
		gRaidPublishResolvedTextLength = static_cast<uint32_t>(currentLength);

		if (gActiveRaidListManager == nullptr || currentLength == 0)
			return;

		const std::string currentTitle(reinterpret_cast<const char*>(Source + 1), currentLength);
		const auto overrideTitle = ResolveRaidPublishTitleOverrideForHook(*gActiveRaidListManager, Source, currentTitle);
		if (!overrideTitle.has_value() || overrideTitle->empty() || overrideTitle.value() == currentTitle)
			return;

		const std::size_t copyLength = std::min<std::size_t>(overrideTitle->size(), gRaidPublishResolvedTextStorage.size() - 1);
		std::memcpy(gRaidPublishResolvedTextStorage.data(), overrideTitle->data(), copyLength);
		gRaidPublishResolvedTextStorage[copyLength] = '\0';
		gRaidPublishResolvedTextPointer = gRaidPublishResolvedTextStorage.data();
		gRaidPublishResolvedTextLength = static_cast<uint32_t>(copyLength);
		Logger::Log(
			"Raid publish render override: %s -> %s",
			currentTitle.c_str(),
			overrideTitle->c_str());
	}

	void __stdcall PrepareRaidPublishAnsiText(void* WidgetText, const char* Source)
	{
		(void)WidgetText;

		gRaidPublishResolvedTextPointer = Source;
		gRaidPublishResolvedTextLength = 0;

		if (Source == nullptr)
			return;

		const auto sourceLength = static_cast<uint32_t>(*reinterpret_cast<const uint32_t*>(Source - sizeof(uint32_t)));
		gRaidPublishResolvedTextLength = sourceLength;

		if (gActiveRaidListManager == nullptr || sourceLength == 0)
			return;

		const std::string currentTitle(Source, Source + sourceLength);
		const auto overrideTitle = ResolveRaidPublishTitleOverrideForHook(*gActiveRaidListManager, nullptr, currentTitle);
		if (!overrideTitle.has_value() || overrideTitle->empty() || overrideTitle.value() == currentTitle)
			return;

		const std::size_t copyLength = std::min<std::size_t>(overrideTitle->size(), gRaidPublishResolvedTextStorage.size() - 1);
		std::memcpy(gRaidPublishResolvedTextStorage.data(), overrideTitle->data(), copyLength);
		gRaidPublishResolvedTextStorage[copyLength] = '\0';
		gRaidPublishResolvedTextPointer = gRaidPublishResolvedTextStorage.data();
		gRaidPublishResolvedTextLength = static_cast<uint32_t>(copyLength);
		Logger::Log(
			"Raid publish ansi override: %s -> %s",
			currentTitle.c_str(),
			overrideTitle->c_str());
	}

	void __declspec(naked) hkRaidPublishTitleCopy() noexcept
	{
		__asm
		{
			pushad;
			pushfd;

			movzx ecx, cl;
			push ecx;
			push edx;
			push eax;
			call BeforeRaidPublishTitleCopy;

			popfd;
			popad;

			jmp gRaidPublishTitleCopyFunction;
		}
	}

	void __declspec(naked) hkRaidPublishLabelSet() noexcept
	{
		__asm
		{
			pushad;
			pushfd;

			push edx;
			push eax;
			call PrepareRaidPublishShortText;

			popfd;
			popad;

			mov edx, gRaidPublishResolvedTextPointer;
			mov ecx, gRaidPublishResolvedTextLength;
			jmp gRaidPublishSetTextTailFunction;
		}
	}

	void __declspec(naked) hkRaidPublishAnsiLabelSet() noexcept
	{
		__asm
		{
			pushad;
			pushfd;

			push edx;
			push eax;
			call PrepareRaidPublishAnsiText;

			popfd;
			popad;

			mov edx, gRaidPublishResolvedTextPointer;
			mov ecx, gRaidPublishResolvedTextLength;
			jmp gRaidPublishSetTextTailFunction;
		}
	}

	[[nodiscard]] std::optional<std::wstring> AnsiToWide(const std::string& Text)
	{
		if (Text.empty())
			return std::wstring();

		const int length = MultiByteToWideChar(CP_ACP, 0, Text.c_str(), -1, nullptr, 0);
		if (length <= 0)
			return std::nullopt;

		std::wstring wide(static_cast<std::size_t>(length - 1), L'\0');
		if (MultiByteToWideChar(CP_ACP, 0, Text.c_str(), -1, wide.data(), length) <= 0)
			return std::nullopt;

		return wide;
	}

	[[nodiscard]] std::optional<std::string> WideToAnsi(std::wstring_view Text)
	{
		if (Text.empty())
			return std::string();

		const int length = WideCharToMultiByte(CP_ACP, 0, Text.data(), static_cast<int>(Text.size()), nullptr, 0, nullptr, nullptr);
		if (length <= 0)
			return std::nullopt;

		std::string narrow(static_cast<std::size_t>(length), '\0');
		if (WideCharToMultiByte(CP_ACP, 0, Text.data(), static_cast<int>(Text.size()), narrow.data(), length, nullptr, nullptr) <= 0)
			return std::nullopt;

		return narrow;
	}

	[[nodiscard]] uintptr_t GetExeBase() noexcept
	{
		return reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
	}

	[[nodiscard]] bool IsReadableRange(const void* Address, std::size_t Size) noexcept
	{
		if (Address == nullptr || Size == 0)
			return false;

		MEMORY_BASIC_INFORMATION mbi{};
		if (VirtualQuery(Address, &mbi, sizeof(mbi)) == 0)
			return false;

		if (mbi.State != MEM_COMMIT || (mbi.Protect & PAGE_GUARD) != 0)
			return false;

		const DWORD protection = mbi.Protect & 0xff;
		switch (protection)
		{
		case PAGE_NOACCESS:
		case PAGE_EXECUTE:
			return false;
		default:
			break;
		}

		const auto start = reinterpret_cast<uintptr_t>(Address);
		const auto end = start + Size;
		const auto regionStart = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
		const auto regionEnd = regionStart + mbi.RegionSize;
		return start >= regionStart && end >= start && end <= regionEnd;
	}

	[[nodiscard]] uintptr_t ResolveRaidPublishState() noexcept
	{
		const uintptr_t exeBase = GetExeBase();
		if (exeBase == 0)
			return 0;

		const auto* stateStorage =
			reinterpret_cast<const uintptr_t*>(exeBase + kRaidPublishListStateGlobalRva);
		if (!IsReadableRange(stateStorage, sizeof(uintptr_t)))
			return 0;

		const uintptr_t publishState = *stateStorage;
		if (!IsReadableRange(reinterpret_cast<const void*>(publishState), kRaidPublishTitleOffset + kRaidPublishEntryStride))
			return 0;

		return publishState;
	}

	[[nodiscard]] RaidListUiBinding GetUiBinding(RaidListHeader Header) noexcept
	{
		switch (Header)
		{
		case RaidListHeader::Standard:
		case RaidListHeader::StandardHd:
		case RaidListHeader::Sky:
			return { kStandardRaidListWindowGlobalRva, 0x1e, 0x1d };
		case RaidListHeader::Family:
		case RaidListHeader::FamilyHd:
			return { kFamilyRaidListWindowGlobalRva, 0x1e, 0x1d };
		case RaidListHeader::Variant:
		case RaidListHeader::SkyVariant:
			return { kVariantRaidListWindowGlobalRva, 0x1d, std::nullopt };
		default:
			return {};
		}
	}

	[[nodiscard]] bool TryResolvePageLabels(
		RaidListHeader Header,
		TEWLabel*& PrimaryLabel,
		TEWLabel*& SecondaryLabel) noexcept
	{
		PrimaryLabel = nullptr;
		SecondaryLabel = nullptr;

		const uintptr_t exeBase = GetExeBase();
		if (exeBase == 0)
			return false;

		const RaidListUiBinding binding = GetUiBinding(Header);
		if (binding.WindowGlobalRva == 0 || binding.PrimaryLabelIndex < 0)
			return false;

		const uintptr_t widgetStorage =
			*reinterpret_cast<const uintptr_t*>(exeBase + binding.WindowGlobalRva);
		if (widgetStorage == 0)
			return false;

		const auto* widgetSlots = *reinterpret_cast<int* const*>(widgetStorage);
		if (widgetSlots == nullptr)
			return false;

		PrimaryLabel = reinterpret_cast<TEWLabel*>(widgetSlots[binding.PrimaryLabelIndex]);
		if (binding.SecondaryLabelIndex.has_value())
			SecondaryLabel = reinterpret_cast<TEWLabel*>(widgetSlots[binding.SecondaryLabelIndex.value()]);

		return PrimaryLabel != nullptr || SecondaryLabel != nullptr;
	}

	[[nodiscard]] std::string CatalogToCpp(const RaidListCatalog& Catalog, const std::string& VariableName)
	{
		std::ostringstream stream;
		stream << "RaidListCatalog " << VariableName << " =\n";
		stream << "{\n";
		stream << "    .Pages =\n";
		stream << "    {\n";

		for (const auto& page : Catalog.Pages)
		{
			stream << "        {\n";
			stream << "            .Header = " << ToHeaderEnumName(page.Header) << ",\n";
			stream << "            .FilterStart = " << page.FilterStart << ",\n";
			stream << "            .FilterEnd = " << page.FilterEnd << ",\n";
			stream << "            .RaidType = " << page.RaidType << ",\n";
			stream << "            .Entries =\n";
			stream << "            {\n";

			for (const auto& entry : page.Entries)
			{
				stream << "                {\n";
				stream << "                    .MinLevel = " << entry.MinLevel << ",\n";
				stream << "                    .MaxLevel = " << entry.MaxLevel << ",\n";
				stream << "                    .VisualPrimary = " << entry.VisualPrimary << ",\n";
				stream << "                    .VisualSecondary = " << entry.VisualSecondary << ",\n";
				stream << "                    .Name = \"" << EscapeCppString(entry.Name) << "\",\n";
				stream << "                    .VisualTertiary = " << entry.VisualTertiary << ",\n";
				stream << "                    .RaidId = " << entry.RaidId << ",\n";
				stream << "                    .MemberCount = " << entry.MemberCount << ",\n";
				stream << "                },\n";
			}

			stream << "            },\n";
			if (page.RowName.has_value())
				stream << "            .RowName = std::string(\"" << EscapeCppString(page.RowName.value()) << "\"),\n";
			if (page.PrimaryLabel.has_value())
				stream << "            .PrimaryLabel = std::wstring(L\"" << EscapeCppWString(page.PrimaryLabel.value()) << "\"),\n";
			if (page.SecondaryLabel.has_value())
				stream << "            .SecondaryLabel = std::wstring(L\"" << EscapeCppWString(page.SecondaryLabel.value()) << "\"),\n";
			stream << "        },\n";
		}

		stream << "    },\n";
		stream << "};";
		return stream.str();
	}

	[[nodiscard]] std::string PublishCatalogToCpp(const RaidPublishCatalog& Catalog, const std::string& VariableName)
	{
		std::ostringstream stream;
		stream << "RaidPublishCatalog " << VariableName << " =\n";
		stream << "{\n";
		stream << "    .Pages =\n";
		stream << "    {\n";

		for (const auto& page : Catalog.Pages)
		{
			stream << "        {\n";
			stream << "            .Type = " << page.Type << ",\n";
			stream << "            .Entries =\n";
			stream << "            {\n";

			for (const auto& entry : page.Entries)
			{
				stream << "                {\n";
				stream << "                    .RaidType = " << entry.RaidType << ",\n";
				stream << "                    .MinLevel = " << entry.MinLevel << ",\n";
				stream << "                    .MaxLevel = " << entry.MaxLevel << ",\n";
				stream << "                    .LeaderName = \"" << EscapeCppString(entry.LeaderName) << "\",\n";
				stream << "                    .LeaderLevel = " << entry.LeaderLevel << ",\n";
				stream << "                    .LeaderMorph = " << entry.LeaderMorph << ",\n";
				stream << "                    .LeaderClass = " << entry.LeaderClass << ",\n";
				stream << "                    .LeaderGender = " << entry.LeaderGender << ",\n";
				stream << "                    .MemberCount = " << entry.MemberCount << ",\n";
				stream << "                    .LeaderHeroLevel = " << entry.LeaderHeroLevel << ",\n";
				stream << "                },\n";
			}

			stream << "            },\n";
			stream << "        },\n";
		}

		stream << "    },\n";
		stream << "};";
		return stream.str();
	}

	[[nodiscard]] RaidListPage ApplyPageMetadata(const RaidListPage& BasePage, const RaidListPage& MetadataPage)
	{
		RaidListPage page = BasePage;
		if (MetadataPage.RowName.has_value())
			page.RowName = MetadataPage.RowName;
		if (MetadataPage.PrimaryLabel.has_value())
			page.PrimaryLabel = MetadataPage.PrimaryLabel;
		if (MetadataPage.SecondaryLabel.has_value())
			page.SecondaryLabel = MetadataPage.SecondaryLabel;
		return page;
	}

	[[nodiscard]] RaidListPage BuildDisplayedPage(
		const RaidListPage& ParsedPage,
		const std::optional<RaidListPage>& NativePage,
		const CustomRaidListPage* CustomPage)
	{
		RaidListPage displayedPage = ParsedPage;

		if (NativePage.has_value())
			displayedPage = ApplyPageMetadata(displayedPage, NativePage.value());

		if (CustomPage == nullptr)
			return displayedPage;

		if (CustomPage->MergeMode == RaidListMergeMode::Replace)
		{
			displayedPage.Header = CustomPage->Page.Header;
			displayedPage.RaidType = CustomPage->Page.RaidType;
			displayedPage.FilterStart = CustomPage->Page.FilterStart;
			displayedPage.FilterEnd = CustomPage->Page.FilterEnd;
			if (!CustomPage->Page.Entries.empty())
				displayedPage.Entries = CustomPage->Page.Entries;
		}
		else
		{
			displayedPage.Entries.insert(
				displayedPage.Entries.end(),
				CustomPage->Page.Entries.begin(),
				CustomPage->Page.Entries.end());
		}

		return ApplyPageMetadata(displayedPage, CustomPage->Page);
	}

	[[nodiscard]] RaidPublishPage BuildDisplayedPublishPage(
		const RaidPublishPage& ParsedPage,
		const CustomRaidPublishPage* CustomPage)
	{
		if (CustomPage == nullptr)
			return ParsedPage;

		if (CustomPage->MergeMode == RaidListMergeMode::Replace)
			return CustomPage->Page;

		RaidPublishPage displayedPage = ParsedPage;
		displayedPage.Entries.insert(
			displayedPage.Entries.end(),
			CustomPage->Page.Entries.begin(),
			CustomPage->Page.Entries.end());
		return displayedPage;
	}
}

std::optional<std::string> ResolveRaidPublishTitleOverrideForHook(
	const RaidListManager& Manager,
	const uint8_t* Destination,
	std::string_view Title)
{
	return Manager.resolvePublishedTitleOverride(Destination, Title);
}

RaidListManager::RaidListManager(const RaidListManagerConfig& Config, PacketManager& PacketManager) noexcept
	: Manager(Config, "RaidListManager")
	, packetManager(PacketManager)
{}

void RaidListManager::SetCustomCatalog(const RaidListCatalog& Catalog, RaidListMergeMode MergeMode)
{
	std::lock_guard<std::mutex> lock(mutex);
	customPages.clear();

	for (const auto& page : Catalog.Pages)
	{
		const RaidListPage normalizedPage = NormalizePage(page);
		customPages[{ normalizedPage.Header, normalizedPage.RaidType }] = { normalizedPage, MergeMode };
	}
}

void RaidListManager::SetCustomPublishCatalog(const RaidPublishCatalog& Catalog, RaidListMergeMode MergeMode)
{
	std::lock_guard<std::mutex> lock(mutex);
	customPublishPages.clear();

	for (const auto& page : Catalog.Pages)
	{
		const RaidPublishPage normalizedPage = NormalizePublishPage(page);
		customPublishPages[normalizedPage.Type] = { normalizedPage, MergeMode };
	}
}

RaidListCatalog RaidListManager::GetNativeCatalog(RaidListHeader Header) const
{
	return CreateClientNativeRaidCatalog(Header);
}

RaidListCatalog RaidListManager::GetClientCatalog() const
{
	RaidListCatalog catalog;

	std::lock_guard<std::mutex> lock(mutex);
	for (const auto& [key, page] : clientPages)
		catalog.Pages.push_back(page);

	return catalog;
}

RaidListCatalog RaidListManager::GetCustomCatalog() const
{
	RaidListCatalog catalog;

	std::lock_guard<std::mutex> lock(mutex);
	for (const auto& [key, page] : customPages)
		catalog.Pages.push_back(page.Page);

	return catalog;
}

RaidPublishCatalog RaidListManager::GetClientPublishCatalog() const
{
	RaidPublishCatalog catalog;

	std::lock_guard<std::mutex> lock(mutex);
	for (const auto& [type, page] : clientPublishPages)
		catalog.Pages.push_back(page);

	return catalog;
}

RaidPublishCatalog RaidListManager::GetCustomPublishCatalog() const
{
	RaidPublishCatalog catalog;

	std::lock_guard<std::mutex> lock(mutex);
	for (const auto& [type, page] : customPublishPages)
		catalog.Pages.push_back(page.Page);

	return catalog;
}

bool RaidListManager::CloneClientPageToCustom(RaidListHeader Header, int RaidType, RaidListMergeMode MergeMode)
{
	std::lock_guard<std::mutex> lock(mutex);
	const auto clientPageIt = clientPages.find({ Header, RaidType });
	if (clientPageIt != clientPages.end())
	{
		customPages[{ Header, RaidType }] = { clientPageIt->second, MergeMode };
		return true;
	}

	const auto nativePage = GetNativePage(Header, RaidType);
	if (!nativePage.has_value())
		return false;

	customPages[{ Header, RaidType }] = { nativePage.value(), MergeMode };
	return true;
}

bool RaidListManager::CloneNativePageToCustom(RaidListHeader Header, int RaidType, RaidListMergeMode MergeMode)
{
	const auto nativePage = GetNativePage(Header, RaidType);
	if (!nativePage.has_value())
		return false;

	std::lock_guard<std::mutex> lock(mutex);
	customPages[{ Header, RaidType }] = { nativePage.value(), MergeMode };
	return true;
}

bool RaidListManager::CloneClientPublishPageToCustom(int Type, RaidListMergeMode MergeMode)
{
	std::lock_guard<std::mutex> lock(mutex);
	const auto clientPageIt = clientPublishPages.find(Type);
	if (clientPageIt == clientPublishPages.end())
		return false;

	customPublishPages[Type] = { clientPageIt->second, MergeMode };
	return true;
}

void RaidListManager::AddCustomRaid(RaidListHeader Header, int RaidType, const RaidListEntry& Entry, RaidListMergeMode MergeMode)
{
	std::lock_guard<std::mutex> lock(mutex);
	auto& customPage = customPages[{ Header, RaidType }];
	customPage.Page.Header = Header;
	customPage.Page.RaidType = RaidType;
	customPage.MergeMode = MergeMode;
	customPage.Page.Entries.push_back(Entry);
	customPage.Page = NormalizePage(customPage.Page);
}

void RaidListManager::AddCustomPublishedRaid(int Type, const RaidPublishEntry& Entry, RaidListMergeMode MergeMode)
{
	std::lock_guard<std::mutex> lock(mutex);
	auto& customPage = customPublishPages[Type];
	customPage.Page.Type = Type;
	customPage.MergeMode = MergeMode;
	customPage.Page.Entries.push_back(Entry);
	customPage.Page = NormalizePublishPage(customPage.Page);
}

bool RaidListManager::UpdateCustomRaid(RaidListHeader Header, int RaidType, int RaidId, const RaidListEntry& Entry)
{
	std::lock_guard<std::mutex> lock(mutex);
	auto it = customPages.find({ Header, RaidType });
	if (it == customPages.end())
	{
		const auto clientPageIt = clientPages.find({ Header, RaidType });
		if (clientPageIt != clientPages.end())
		{
			it = customPages.emplace(std::make_pair(Header, RaidType),
				CustomRaidListPage{ clientPageIt->second, RaidListMergeMode::Replace }).first;
		}
		else
		{
			const auto nativePage = GetNativePage(Header, RaidType);
			if (!nativePage.has_value())
				return false;

			it = customPages.emplace(std::make_pair(Header, RaidType),
				CustomRaidListPage{ nativePage.value(), RaidListMergeMode::Replace }).first;
		}
	}

	for (auto& existingEntry : it->second.Page.Entries)
	{
		if (existingEntry.RaidId != RaidId)
			continue;

		RaidListEntry updatedEntry = Entry;
		if (updatedEntry.RaidId == 0)
			updatedEntry.RaidId = RaidId;

		existingEntry = std::move(updatedEntry);
		it->second.Page = NormalizePage(it->second.Page);
		return true;
	}

	return false;
}

bool RaidListManager::RemoveCustomRaid(RaidListHeader Header, int RaidType, int RaidId)
{
	std::lock_guard<std::mutex> lock(mutex);
	auto it = customPages.find({ Header, RaidType });
	if (it == customPages.end())
	{
		const auto clientPageIt = clientPages.find({ Header, RaidType });
		if (clientPageIt != clientPages.end())
		{
			it = customPages.emplace(std::make_pair(Header, RaidType),
				CustomRaidListPage{ clientPageIt->second, RaidListMergeMode::Replace }).first;
		}
		else
		{
			const auto nativePage = GetNativePage(Header, RaidType);
			if (!nativePage.has_value())
				return false;

			it = customPages.emplace(std::make_pair(Header, RaidType),
				CustomRaidListPage{ nativePage.value(), RaidListMergeMode::Replace }).first;
		}
	}

	if (!it->second.Page.RemoveEntry(RaidId))
		return false;

	it->second.Page = NormalizePage(it->second.Page);
	return true;
}

bool RaidListManager::UpdateCustomPublishedRaid(int Type, int RaidType, const std::string& LeaderName, const RaidPublishEntry& Entry)
{
	std::lock_guard<std::mutex> lock(mutex);
	auto it = customPublishPages.find(Type);
	if (it == customPublishPages.end())
	{
		const auto clientPageIt = clientPublishPages.find(Type);
		if (clientPageIt == clientPublishPages.end())
			return false;

		it = customPublishPages.emplace(
			Type,
			CustomRaidPublishPage{ clientPageIt->second, RaidListMergeMode::Replace }).first;
	}

	for (auto& existingEntry : it->second.Page.Entries)
	{
		if (existingEntry.RaidType != RaidType || existingEntry.LeaderName != LeaderName)
			continue;

		RaidPublishEntry updatedEntry = Entry;
		if (updatedEntry.RaidType == 0)
			updatedEntry.RaidType = RaidType;
		if (updatedEntry.LeaderName.empty())
			updatedEntry.LeaderName = LeaderName;

		existingEntry = std::move(updatedEntry);
		it->second.Page = NormalizePublishPage(it->second.Page);
		return true;
	}

	return false;
}

bool RaidListManager::RemoveCustomPublishedRaid(int Type, int RaidType, const std::string& LeaderName)
{
	std::lock_guard<std::mutex> lock(mutex);
	auto it = customPublishPages.find(Type);
	if (it == customPublishPages.end())
	{
		const auto clientPageIt = clientPublishPages.find(Type);
		if (clientPageIt == clientPublishPages.end())
			return false;

		it = customPublishPages.emplace(
			Type,
			CustomRaidPublishPage{ clientPageIt->second, RaidListMergeMode::Replace }).first;
	}

	if (!it->second.Page.RemoveEntry(RaidType, LeaderName))
		return false;

	it->second.Page = NormalizePublishPage(it->second.Page);
	return true;
}

bool RaidListManager::initialize() noexcept
{
	if (isInitialized)
		return true;

	SetCustomCatalog(config.CustomCatalog, config.CustomCatalogMergeMode);
	SetCustomPublishCatalog(config.CustomPublishCatalog, config.CustomPublishCatalogMergeMode);

	for (const auto& customPage : config.CustomPages)
		SetCustomPage(customPage);
	for (const auto& customPage : config.CustomPublishPages)
		SetCustomPublishPage(customPage);

	if (!config.Enabled)
	{
		isInitialized = true;
		return true;
	}

	packetManager.Subscribe(PacketType::RCVD, ToPacketHeader(RaidListHeader::Standard),
		[this](std::string& packet) { onRaidListPacket(RaidListHeader::Standard, packet); });
	packetManager.Subscribe(PacketType::RCVD, ToPacketHeader(RaidListHeader::StandardHd),
		[this](std::string& packet) { onRaidListPacket(RaidListHeader::StandardHd, packet); });
	packetManager.Subscribe(PacketType::RCVD, ToPacketHeader(RaidListHeader::Family),
		[this](std::string& packet) { onRaidListPacket(RaidListHeader::Family, packet); });
	packetManager.Subscribe(PacketType::RCVD, ToPacketHeader(RaidListHeader::FamilyHd),
		[this](std::string& packet) { onRaidListPacket(RaidListHeader::FamilyHd, packet); });
	packetManager.Subscribe(PacketType::RCVD, ToPacketHeader(RaidListHeader::Sky),
		[this](std::string& packet) { onRaidListPacket(RaidListHeader::Sky, packet); });
	packetManager.Subscribe(PacketType::RCVD, ToPacketHeader(RaidListHeader::Variant),
		[this](std::string& packet) { onRaidListPacket(RaidListHeader::Variant, packet); });
	packetManager.Subscribe(PacketType::RCVD, ToPacketHeader(RaidListHeader::SkyVariant),
		[this](std::string& packet) { onRaidListPacket(RaidListHeader::SkyVariant, packet); });
	packetManager.Subscribe(PacketType::RCVD, ToPublishPacketHeader(),
		[this](std::string& packet) { onRaidPublishPacket(packet); });

	const uintptr_t exeBase = GetExeBase();
	if (exeBase == 0)
	{
		Logger::Error("Failed resolving executable base for raid publish title hooks");
		return false;
	}

	gActiveRaidListManager = this;
	gRaidPublishTitleCopyFunction = exeBase + kRaidPublishTitleCopyFunctionRva;
	gRaidPublishSetTextFunction = exeBase + kRaidPublishSetTextFunctionRva;
	gRaidPublishAnsiSetTextFunction = exeBase + kRaidPublishAnsiSetTextFunctionRva;
	gRaidPublishSetTextTailFunction = exeBase + kRaidPublishSetTextTailFunctionRva;

	auto* existingTitleCopyCallsite = reinterpret_cast<BYTE*>(exeBase + kRaidPublishTitleCopyExistingCallsiteRva);
	auto* appendTitleCopyCallsite = reinterpret_cast<BYTE*>(exeBase + kRaidPublishTitleCopyAppendCallsiteRva);
	auto* setTextFunction = reinterpret_cast<BYTE*>(gRaidPublishSetTextFunction);
	auto* ansiSetTextFunction = reinterpret_cast<BYTE*>(gRaidPublishAnsiSetTextFunction);
	auto* visibleRenderCallsite = reinterpret_cast<BYTE*>(exeBase + kRaidPublishRenderVisibleCallsiteRva);
	auto* selectedRenderCallsite = reinterpret_cast<BYTE*>(exeBase + kRaidPublishRenderSelectedCallsiteRva);
	if (!PatchRelativeCall(existingTitleCopyCallsite, hkRaidPublishTitleCopy, gRaidPublishTitleExistingCallBackup))
	{
		Logger::Error("Failed installing existing raid publish title hook at %x", existingTitleCopyCallsite);
		gActiveRaidListManager = nullptr;
		gRaidPublishSetTextFunction = 0;
		gRaidPublishAnsiSetTextFunction = 0;
		gRaidPublishSetTextTailFunction = 0;
		return false;
	}

	if (!PatchRelativeCall(appendTitleCopyCallsite, hkRaidPublishTitleCopy, gRaidPublishTitleAppendCallBackup))
	{
		RestorePatchedCall(existingTitleCopyCallsite, gRaidPublishTitleExistingCallBackup);
		gRaidPublishTitleExistingCallBackup = {};
		Logger::Error("Failed installing append raid publish title hook at %x", appendTitleCopyCallsite);
		gActiveRaidListManager = nullptr;
		gRaidPublishSetTextFunction = 0;
		gRaidPublishAnsiSetTextFunction = 0;
		gRaidPublishSetTextTailFunction = 0;
		return false;
	}

	gRaidPublishTitleHooksInstalled = true;
	Logger::Log(
		"Installed raid publish title pre-copy hooks at %x and %x (copy=%x)",
		existingTitleCopyCallsite,
		appendTitleCopyCallsite,
		reinterpret_cast<void*>(gRaidPublishTitleCopyFunction));

	if (!PatchRelativeJump(setTextFunction, hkRaidPublishLabelSet, gRaidPublishSetTextFunctionBackup))
	{
		RestorePatchedCall(existingTitleCopyCallsite, gRaidPublishTitleExistingCallBackup);
		RestorePatchedCall(appendTitleCopyCallsite, gRaidPublishTitleAppendCallBackup);
		gRaidPublishTitleExistingCallBackup = {};
		gRaidPublishTitleAppendCallBackup = {};
		gRaidPublishTitleHooksInstalled = false;
		gActiveRaidListManager = nullptr;
		gRaidPublishTitleCopyFunction = 0;
		gRaidPublishSetTextFunction = 0;
		gRaidPublishAnsiSetTextFunction = 0;
		gRaidPublishSetTextTailFunction = 0;
		Logger::Error("Failed installing raid publish setText wrapper hook at %x", setTextFunction);
		return false;
	}

	gRaidPublishSetTextWrapperHookInstalled = true;
	Logger::Log(
		"Installed raid publish setText wrapper hook at %x (tail=%x)",
		setTextFunction,
		reinterpret_cast<void*>(gRaidPublishSetTextTailFunction));

	if (!PatchRelativeJump(ansiSetTextFunction, hkRaidPublishAnsiLabelSet, gRaidPublishAnsiSetTextFunctionBackup))
	{
		RestorePatchedCall(setTextFunction, gRaidPublishSetTextFunctionBackup);
		gRaidPublishSetTextFunctionBackup = {};
		gRaidPublishSetTextWrapperHookInstalled = false;
		RestorePatchedCall(existingTitleCopyCallsite, gRaidPublishTitleExistingCallBackup);
		RestorePatchedCall(appendTitleCopyCallsite, gRaidPublishTitleAppendCallBackup);
		gRaidPublishTitleExistingCallBackup = {};
		gRaidPublishTitleAppendCallBackup = {};
		gRaidPublishTitleHooksInstalled = false;
		gActiveRaidListManager = nullptr;
		gRaidPublishTitleCopyFunction = 0;
		gRaidPublishSetTextFunction = 0;
		gRaidPublishAnsiSetTextFunction = 0;
		gRaidPublishSetTextTailFunction = 0;
		Logger::Error("Failed installing raid publish ansi setText wrapper hook at %x", ansiSetTextFunction);
		return false;
	}

	gRaidPublishAnsiSetTextWrapperHookInstalled = true;
	Logger::Log("Installed raid publish ansi setText wrapper hook at %x", ansiSetTextFunction);

	if (!PatchRelativeCall(visibleRenderCallsite, hkRaidPublishLabelSet, gRaidPublishRenderVisibleCallBackup))
	{
		RestorePatchedCall(ansiSetTextFunction, gRaidPublishAnsiSetTextFunctionBackup);
		gRaidPublishAnsiSetTextFunctionBackup = {};
		gRaidPublishAnsiSetTextWrapperHookInstalled = false;
		RestorePatchedCall(setTextFunction, gRaidPublishSetTextFunctionBackup);
		gRaidPublishSetTextFunctionBackup = {};
		gRaidPublishSetTextWrapperHookInstalled = false;
		RestorePatchedCall(existingTitleCopyCallsite, gRaidPublishTitleExistingCallBackup);
		RestorePatchedCall(appendTitleCopyCallsite, gRaidPublishTitleAppendCallBackup);
		gRaidPublishTitleExistingCallBackup = {};
		gRaidPublishTitleAppendCallBackup = {};
		gRaidPublishTitleHooksInstalled = false;
		gActiveRaidListManager = nullptr;
		gRaidPublishTitleCopyFunction = 0;
		gRaidPublishSetTextFunction = 0;
		gRaidPublishAnsiSetTextFunction = 0;
		gRaidPublishSetTextTailFunction = 0;
		Logger::Error("Failed installing visible raid publish render hook at %x", visibleRenderCallsite);
		return false;
	}

	if (!PatchRelativeCall(selectedRenderCallsite, hkRaidPublishLabelSet, gRaidPublishRenderSelectedCallBackup))
	{
		RestorePatchedCall(visibleRenderCallsite, gRaidPublishRenderVisibleCallBackup);
		gRaidPublishRenderVisibleCallBackup = {};
		RestorePatchedCall(ansiSetTextFunction, gRaidPublishAnsiSetTextFunctionBackup);
		gRaidPublishAnsiSetTextFunctionBackup = {};
		gRaidPublishAnsiSetTextWrapperHookInstalled = false;
		RestorePatchedCall(setTextFunction, gRaidPublishSetTextFunctionBackup);
		gRaidPublishSetTextFunctionBackup = {};
		gRaidPublishSetTextWrapperHookInstalled = false;
		RestorePatchedCall(existingTitleCopyCallsite, gRaidPublishTitleExistingCallBackup);
		RestorePatchedCall(appendTitleCopyCallsite, gRaidPublishTitleAppendCallBackup);
		gRaidPublishTitleExistingCallBackup = {};
		gRaidPublishTitleAppendCallBackup = {};
		gRaidPublishTitleHooksInstalled = false;
		gActiveRaidListManager = nullptr;
		gRaidPublishTitleCopyFunction = 0;
		gRaidPublishSetTextFunction = 0;
		gRaidPublishAnsiSetTextFunction = 0;
		gRaidPublishSetTextTailFunction = 0;
		Logger::Error("Failed installing selected raid publish render hook at %x", selectedRenderCallsite);
		return false;
	}

	gRaidPublishRenderHooksInstalled = true;
	Logger::Log(
		"Installed raid publish render hooks at %x and %x (setText=%x)",
		visibleRenderCallsite,
		selectedRenderCallsite,
		reinterpret_cast<void*>(gRaidPublishSetTextFunction));

	isInitialized = true;
	return true;
}

bool RaidListManager::unload() noexcept
{
	const uintptr_t exeBase = GetExeBase();
	if (gRaidPublishRenderHooksInstalled && exeBase != 0)
	{
		RestorePatchedCall(
			reinterpret_cast<BYTE*>(exeBase + kRaidPublishRenderVisibleCallsiteRva),
			gRaidPublishRenderVisibleCallBackup);
		RestorePatchedCall(
			reinterpret_cast<BYTE*>(exeBase + kRaidPublishRenderSelectedCallsiteRva),
			gRaidPublishRenderSelectedCallBackup);
		gRaidPublishRenderVisibleCallBackup = {};
		gRaidPublishRenderSelectedCallBackup = {};
		gRaidPublishRenderHooksInstalled = false;
	}
	if (gRaidPublishSetTextWrapperHookInstalled && gRaidPublishSetTextFunction != 0)
	{
		RestorePatchedCall(reinterpret_cast<BYTE*>(gRaidPublishSetTextFunction), gRaidPublishSetTextFunctionBackup);
		gRaidPublishSetTextFunctionBackup = {};
		gRaidPublishSetTextWrapperHookInstalled = false;
	}
	if (gRaidPublishAnsiSetTextWrapperHookInstalled && gRaidPublishAnsiSetTextFunction != 0)
	{
		RestorePatchedCall(reinterpret_cast<BYTE*>(gRaidPublishAnsiSetTextFunction), gRaidPublishAnsiSetTextFunctionBackup);
		gRaidPublishAnsiSetTextFunctionBackup = {};
		gRaidPublishAnsiSetTextWrapperHookInstalled = false;
	}
	if (gRaidPublishTitleHooksInstalled && exeBase != 0)
	{
		RestorePatchedCall(
			reinterpret_cast<BYTE*>(exeBase + kRaidPublishTitleCopyExistingCallsiteRva),
			gRaidPublishTitleExistingCallBackup);
		RestorePatchedCall(
			reinterpret_cast<BYTE*>(exeBase + kRaidPublishTitleCopyAppendCallsiteRva),
			gRaidPublishTitleAppendCallBackup);
		gRaidPublishTitleExistingCallBackup = {};
		gRaidPublishTitleAppendCallBackup = {};
		gRaidPublishTitleHooksInstalled = false;
	}
	gRaidPublishAnsiSetTextFunction = 0;
	gRaidPublishSetTextTailFunction = 0;
	gRaidPublishSetTextFunction = 0;
	gRaidPublishTitleCopyFunction = 0;
	gActiveRaidListManager = nullptr;

	std::lock_guard<std::mutex> lock(mutex);
	pendingUiActions.clear();
	pendingInjectedPackets.clear();
	pendingInjectedPublishPackets.clear();
	pendingPublishUiApplies.clear();
	ignoredInjectedPackets.clear();
	activePublishPageType = -1;
	clientPages.clear();
	lastPages.clear();
	customPages.clear();
	clientPublishPages.clear();
	lastPublishPages.clear();
	customPublishPages.clear();
	pageLabelStorage.clear();
	publishRowLabelStorage.clear();
	isInitialized = false;
	return true;
}

void RaidListManager::tick() noexcept
{
	std::deque<PendingUiAction> uiActions;
	std::optional<PendingInjectedPacket> injectedPacket;
	std::optional<std::string> injectedPublishPacket;
	std::deque<int> publishUiApplies;
	{
		std::lock_guard<std::mutex> lock(mutex);
		uiActions.swap(pendingUiActions);
		if (!pendingInjectedPackets.empty())
		{
			injectedPacket = pendingInjectedPackets.front();
			pendingInjectedPackets.pop_front();
			ignoredInjectedPackets.push_back(injectedPacket->Packet);
		}
		if (!pendingInjectedPublishPackets.empty())
		{
			injectedPublishPacket = pendingInjectedPublishPackets.front();
			pendingInjectedPublishPackets.pop_front();
			ignoredInjectedPackets.push_back(injectedPublishPacket.value());
		}
		publishUiApplies.swap(pendingPublishUiApplies);
	}

	for (const auto& action : uiActions)
	{
		if (action.Type == PendingUiActionType::CaptureClientMetadata)
			captureClientPageMetadata(action.Key);
		else
			applyDisplayedPageMetadata(action.Key);
	}

	if (injectedPacket.has_value())
	{
		packetManager.Receive(injectedPacket->Packet);
		applyDisplayedPageMetadata(injectedPacket->Key);
	}

	if (injectedPublishPacket.has_value())
	{
		packetManager.Receive(injectedPublishPacket.value());
		const auto injectedPage = ParsePublishPacket(injectedPublishPacket.value());
		if (injectedPage.has_value())
			applyDisplayedPublishTitles(injectedPage->Type);
	}

	for (const int type : publishUiApplies)
		applyDisplayedPublishTitles(type);

	applyDisplayedPublishTitles(-1);
}

void RaidListManager::SetCustomPage(const CustomRaidListPage& CustomPage)
{
	const RaidListPage normalizedPage = NormalizePage(CustomPage.Page);
	std::lock_guard<std::mutex> lock(mutex);
	customPages[{ normalizedPage.Header, normalizedPage.RaidType }] = { normalizedPage, CustomPage.MergeMode };
}

void RaidListManager::SetCustomPublishPage(const CustomRaidPublishPage& CustomPage)
{
	const RaidPublishPage normalizedPage = NormalizePublishPage(CustomPage.Page);
	std::lock_guard<std::mutex> lock(mutex);
	customPublishPages[normalizedPage.Type] = { normalizedPage, CustomPage.MergeMode };
}

void RaidListManager::ClearCustomPage(RaidListHeader Header, int RaidType)
{
	std::lock_guard<std::mutex> lock(mutex);
	customPages.erase({ Header, RaidType });
}

void RaidListManager::ClearCustomPublishPage(int Type)
{
	std::lock_guard<std::mutex> lock(mutex);
	customPublishPages.erase(Type);
}

void RaidListManager::ShowPage(const RaidListPage& Page)
{
	const RaidListPage normalizedPage = NormalizePage(Page);
	const PageKey key{ normalizedPage.Header, normalizedPage.RaidType };
	{
		std::lock_guard<std::mutex> lock(mutex);
		lastPages[key] = normalizedPage;
	}

	queueInjectedPacket(key, SerializePacket(normalizedPage));
}

void RaidListManager::ShowPublishPage(const RaidPublishPage& Page)
{
	const RaidPublishPage normalizedPage = NormalizePublishPage(Page);
	{
		std::lock_guard<std::mutex> lock(mutex);
		lastPublishPages[normalizedPage.Type] = normalizedPage;
		activePublishPageType = normalizedPage.Type;
	}

	queueInjectedPublishPacket(SerializePublishPacket(normalizedPage));
}

bool RaidListManager::ShowCustomPage(RaidListHeader Header, int RaidType)
{
	RaidListPage page;
	{
		std::lock_guard<std::mutex> lock(mutex);
		const auto it = customPages.find({ Header, RaidType });
		if (it == customPages.end())
			return false;

		page = it->second.Page;
	}

	ShowPage(page);
	return true;
}

bool RaidListManager::ShowCustomPublishPage(int Type)
{
	RaidPublishPage page;
	{
		std::lock_guard<std::mutex> lock(mutex);
		const auto it = customPublishPages.find(Type);
		if (it == customPublishPages.end())
			return false;

		page = it->second.Page;
	}

	ShowPublishPage(page);
	return true;
}

std::optional<RaidListPage> RaidListManager::GetLastPage(RaidListHeader Header, int RaidType) const
{
	std::lock_guard<std::mutex> lock(mutex);
	const auto it = lastPages.find({ Header, RaidType });
	if (it == lastPages.end())
		return std::nullopt;

	return it->second;
}

std::optional<RaidPublishPage> RaidListManager::GetLastPublishPage(int Type) const
{
	std::lock_guard<std::mutex> lock(mutex);
	const auto it = lastPublishPages.find(Type);
	if (it == lastPublishPages.end())
		return std::nullopt;

	return it->second;
}

std::string RaidListManager::ExportClientCatalogAsCpp(const std::string& VariableName) const
{
	return CatalogToCpp(GetClientCatalog(), VariableName);
}

std::string RaidListManager::ExportCustomCatalogAsCpp(const std::string& VariableName) const
{
	return CatalogToCpp(GetCustomCatalog(), VariableName);
}

std::string RaidListManager::ExportClientPublishCatalogAsCpp(const std::string& VariableName) const
{
	return PublishCatalogToCpp(GetClientPublishCatalog(), VariableName);
}

std::string RaidListManager::ExportCustomPublishCatalogAsCpp(const std::string& VariableName) const
{
	return PublishCatalogToCpp(GetCustomPublishCatalog(), VariableName);
}

std::string RaidListManager::ToPacketHeader(RaidListHeader Header)
{
	switch (Header)
	{
	case RaidListHeader::Standard:
		return "rdlst";
	case RaidListHeader::StandardHd:
		return "rdlsthd";
	case RaidListHeader::Family:
		return "rdlstf";
	case RaidListHeader::FamilyHd:
		return "rdlstfhd";
	case RaidListHeader::Sky:
		return "rdlstsky";
	case RaidListHeader::Variant:
		return "rdlstv";
	case RaidListHeader::SkyVariant:
		return "rdlstskyv";
	default:
		return "rdlst";
	}
}

std::string RaidListManager::ToPublishPacketHeader()
{
	return "rl";
}

void RaidListManager::onRaidListPacket(RaidListHeader Header, std::string& Packet)
{
	const auto parsedPage = ParsePacket(Header, Packet);
	if (!parsedPage.has_value())
		return;

	const PageKey key{ Header, parsedPage->RaidType };
	const auto nativePage = GetNativePage(Header, parsedPage->RaidType);
	bool shouldCaptureUi = false;
	bool shouldApplyUi = false;
	std::optional<std::string> injectedPacket;
	RaidListPage displayedPage = *parsedPage;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (shouldIgnoreInjectedPacket(Packet))
			return;

		clientPages[key] = *parsedPage;
		shouldCaptureUi = true;

		const auto it = customPages.find(key);
		const CustomRaidListPage* customPage = it == customPages.end() ? nullptr : &it->second;
		displayedPage = NormalizePage(BuildDisplayedPage(*parsedPage, nativePage, customPage));
		lastPages[key] = displayedPage;
		shouldApplyUi = displayedPage.PrimaryLabel.has_value() || displayedPage.SecondaryLabel.has_value();

		const std::string serializedPacket = SerializePacket(displayedPage);
		if (serializedPacket != Packet)
		{
			injectedPacket = serializedPacket;
			shouldApplyUi = false;
		}
	}

	if (shouldCaptureUi)
		queueUiCapture(key);
	if (injectedPacket.has_value())
		queueInjectedPacket(key, injectedPacket.value());
	if (shouldApplyUi)
		queueUiApply(key);
}

void RaidListManager::onRaidPublishPacket(std::string& Packet)
{
	const auto parsedPage = ParsePublishPacket(Packet);
	if (!parsedPage.has_value())
	{
		Logger::Log("Skipped rl packet: %s", Packet.c_str());
		return;
	}

	Logger::Log(
		"Observed rl publish packet type=%d entries=%zu",
		parsedPage->Type,
		parsedPage->Entries.size());

	std::optional<std::string> injectedPacket;
	bool shouldApplyTitles = false;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (shouldIgnoreInjectedPacket(Packet))
			return;

		clientPublishPages[parsedPage->Type] = *parsedPage;

		const auto it = customPublishPages.find(parsedPage->Type);
		const CustomRaidPublishPage* customPage = it == customPublishPages.end() ? nullptr : &it->second;
		const RaidPublishPage displayedPage = NormalizePublishPage(BuildDisplayedPublishPage(*parsedPage, customPage));
		lastPublishPages[displayedPage.Type] = displayedPage;
		activePublishPageType = displayedPage.Type;
		shouldApplyTitles = !displayedPage.Entries.empty();

		const std::string serializedPacket = SerializePublishPacket(displayedPage);
		if (serializedPacket != Packet)
			injectedPacket = serializedPacket;
	}

	if (injectedPacket.has_value())
		queueInjectedPublishPacket(injectedPacket.value());
	else if (shouldApplyTitles)
		queuePublishUiApply(parsedPage->Type);
}

void RaidListManager::captureClientPageMetadata(const PageKey& Key)
{
	TEWLabel* primaryLabel = nullptr;
	TEWLabel* secondaryLabel = nullptr;
	if (!TryResolvePageLabels(Key.first, primaryLabel, secondaryLabel))
		return;

	const auto primaryText = ReadLabelText(primaryLabel);
	const auto secondaryText = ReadLabelText(secondaryLabel);

	std::lock_guard<std::mutex> lock(mutex);
	const auto clientPageIt = clientPages.find(Key);
	if (clientPageIt == clientPages.end())
		return;

	clientPageIt->second.PrimaryLabel = primaryText;
	clientPageIt->second.SecondaryLabel = secondaryText;

	const auto lastPageIt = lastPages.find(Key);
	if (lastPageIt == lastPages.end())
		return;

	if (primaryText.has_value() && !lastPageIt->second.PrimaryLabel.has_value())
		lastPageIt->second.PrimaryLabel = primaryText;
	if (secondaryText.has_value() && !lastPageIt->second.SecondaryLabel.has_value())
		lastPageIt->second.SecondaryLabel = secondaryText;
}

void RaidListManager::applyDisplayedPageMetadata(const PageKey& Key)
{
	std::optional<std::wstring> primaryText;
	std::optional<std::wstring> secondaryText;
	{
		std::lock_guard<std::mutex> lock(mutex);
		const auto pageIt = lastPages.find(Key);
		if (pageIt == lastPages.end())
			return;

		primaryText = pageIt->second.PrimaryLabel;
		secondaryText = pageIt->second.SecondaryLabel;
	}

	if (!primaryText.has_value() && !secondaryText.has_value())
		return;

	TEWLabel* primaryLabel = nullptr;
	TEWLabel* secondaryLabel = nullptr;
	if (!TryResolvePageLabels(Key.first, primaryLabel, secondaryLabel))
		return;

	std::lock_guard<std::mutex> lock(mutex);
	auto& storage = pageLabelStorage[Key];
	if (primaryText.has_value() && primaryLabel != nullptr)
		primaryLabel->setText(StoreDelphiWideText(storage.PrimaryText, primaryText.value()));
	if (secondaryText.has_value() && secondaryLabel != nullptr)
		secondaryLabel->setText(StoreDelphiWideText(storage.SecondaryText, secondaryText.value()));
}

void RaidListManager::applyDisplayedPublishTitles(int Type)
{
	if (Type < 0)
	{
		std::lock_guard<std::mutex> lock(mutex);
		Type = activePublishPageType;
	}

	if (Type < 0)
		return;

	const uintptr_t publishState = ResolveRaidPublishState();
	if (publishState == 0)
		return;

	RaidPublishPage displayedPage;
	{
		std::lock_guard<std::mutex> lock(mutex);
		const auto pageIt = lastPublishPages.find(Type);
		if (pageIt != lastPublishPages.end())
			displayedPage = pageIt->second;
	}

	for (std::size_t i = 0; i < kRaidPublishMaxEntryCount; ++i)
	{
		if (publishState == 0)
			break;

		const uintptr_t rowOffset = i * kRaidPublishEntryStride;
		const int rowKey = *reinterpret_cast<const int*>(publishState + kRaidPublishEntryKeyOffset + rowOffset);
		if (rowKey == 0)
			continue;

		if (i >= displayedPage.Entries.size())
			continue;

		auto* titleBuffer = reinterpret_cast<uint8_t*>(publishState + kRaidPublishTitleOffset + rowOffset);
		const std::string currentTitle = ReadShortAnsiText(titleBuffer, kRaidPublishTitleCapacity);
		if (currentTitle.empty())
			continue;

		const auto desiredTitle = resolveRaidPrimaryLabel(displayedPage.Entries[i].RaidType);
		if (!desiredTitle.has_value() || desiredTitle->empty())
			continue;

		const auto desiredNarrowTitle = WideToAnsi(desiredTitle.value());
		if (!desiredNarrowTitle.has_value())
			continue;

		if (currentTitle != desiredNarrowTitle.value())
			WriteShortAnsiText(titleBuffer, kRaidPublishTitleCapacity, desiredNarrowTitle.value());
	}
}

std::optional<std::string> RaidListManager::resolvePublishedTitleOverride(
	const uint8_t* Destination,
	std::string_view Title) const
{
	std::optional<int> raidType;
	if (const auto rowIndex = ResolvePublishRowIndexFromDestination(Destination); rowIndex.has_value())
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (activePublishPageType >= 0)
		{
			const auto displayedPageIt = lastPublishPages.find(activePublishPageType);
			if (displayedPageIt != lastPublishPages.end() && rowIndex.value() < displayedPageIt->second.Entries.size())
				raidType = displayedPageIt->second.Entries[rowIndex.value()].RaidType;
			else
			{
				const auto clientPageIt = clientPublishPages.find(activePublishPageType);
				if (clientPageIt != clientPublishPages.end() && rowIndex.value() < clientPageIt->second.Entries.size())
					raidType = clientPageIt->second.Entries[rowIndex.value()].RaidType;
			}
		}
	}

	if (!raidType.has_value() && !Title.empty())
	{
		const auto titleWide = AnsiToWide(std::string(Title));
		if (titleWide.has_value())
			raidType = resolveRaidTypeFromPublishedTitle(titleWide.value());
	}

	if (!raidType.has_value())
		return std::nullopt;

	const auto desiredTitle = resolveRaidPrimaryLabel(raidType.value());
	if (!desiredTitle.has_value() || desiredTitle->empty())
		return std::nullopt;

	const auto desiredNarrowTitle = WideToAnsi(desiredTitle.value());
	if (!desiredNarrowTitle.has_value())
		return std::nullopt;

	return desiredNarrowTitle;
}

std::optional<std::wstring> RaidListManager::resolveRaidPrimaryLabel(int RaidType) const
{
	std::lock_guard<std::mutex> lock(mutex);

	for (const auto& [key, page] : customPages)
	{
		if (key.second == RaidType && page.Page.PrimaryLabel.has_value())
			return page.Page.PrimaryLabel;
	}

	for (const auto& [key, page] : lastPages)
	{
		if (key.second == RaidType && page.PrimaryLabel.has_value())
			return page.PrimaryLabel;
	}

	for (const auto& [key, page] : clientPages)
	{
		if (key.second == RaidType && page.PrimaryLabel.has_value())
			return page.PrimaryLabel;
	}

	const auto* nativeDefinition = FindClientNativeRaidDefinition(RaidType);
	if (nativeDefinition == nullptr)
		return std::nullopt;

	return std::wstring(nativeDefinition->DisplayName);
}

std::optional<int> RaidListManager::resolveRaidTypeFromPublishedTitle(std::wstring_view Title) const
{
	if (Title.empty())
		return std::nullopt;

	std::lock_guard<std::mutex> lock(mutex);

	for (const auto& [key, page] : customPages)
	{
		if (page.Page.PrimaryLabel.has_value() && page.Page.PrimaryLabel.value() == Title)
			return key.second;
	}

	for (const auto& [key, page] : lastPages)
	{
		if (page.PrimaryLabel.has_value() && page.PrimaryLabel.value() == Title)
			return key.second;
	}

	for (const auto& [key, page] : clientPages)
	{
		if (page.PrimaryLabel.has_value() && page.PrimaryLabel.value() == Title)
			return key.second;
	}

	for (const auto& definition : GetClientNativeRaidDefinitions())
	{
		if (std::wstring_view(definition.DisplayName) == Title)
			return definition.RaidType;

		const wchar_t* originalDisplayName = GetClientNativeRaidOriginalDisplayName(definition.RaidType);
		if (originalDisplayName != nullptr && std::wstring_view(originalDisplayName) == Title)
			return definition.RaidType;
	}

	return std::nullopt;
}

int RaidListManager::GetMaxEntries(RaidListHeader Header) noexcept
{
	switch (Header)
	{
	case RaidListHeader::Standard:
	case RaidListHeader::StandardHd:
	case RaidListHeader::Sky:
		return 15;
	case RaidListHeader::Family:
	case RaidListHeader::FamilyHd:
	case RaidListHeader::Variant:
	case RaidListHeader::SkyVariant:
		return 40;
	default:
		return 15;
	}
}

std::optional<RaidListPage> RaidListManager::GetNativePage(RaidListHeader Header, int RaidType)
{
	return CreateClientNativeRaidPage(RaidType, Header);
}

std::optional<RaidListPage> RaidListManager::ParsePacket(RaidListHeader Header, const std::string& Packet)
{
	const std::vector<std::string> tokens = Split(Packet, " ");
	if (tokens.size() < 4)
		return std::nullopt;

	RaidListPage page;
	page.Header = Header;
	page.FilterStart = ParseInt(tokens[1]);
	page.FilterEnd = ParseInt(tokens[2]);
	page.RaidType = ParseInt(tokens[3]);

	for (size_t i = 4; i < tokens.size(); ++i)
	{
		if (tokens[i].empty())
			continue;

		std::vector<std::string> fields = Split(tokens[i], ".");
		if (!fields.empty() && fields.back().empty())
			fields.pop_back();

		if (fields.size() < 8)
			continue;

		RaidListEntry entry;
		entry.MinLevel = ParseInt(fields[0]);
		entry.MaxLevel = ParseInt(fields[1]);
		entry.VisualPrimary = ParseInt(fields[2]);
		entry.VisualSecondary = ParseInt(fields[3]);
		entry.Name = fields[4];
		entry.VisualTertiary = ParseInt(fields[5]);
		entry.RaidId = ParseInt(fields[6]);
		entry.MemberCount = ParseInt(fields[7]);
		page.Entries.push_back(std::move(entry));
	}

	return NormalizePage(page);
}

std::optional<RaidPublishPage> RaidListManager::ParsePublishPacket(const std::string& Packet)
{
	const std::vector<std::string> tokens = Split(Packet, " ");
	if (tokens.size() < 2 || tokens[0] != ToPublishPacketHeader())
		return std::nullopt;

	RaidPublishPage page;
	page.Type = ParseInt(tokens[1]);

	for (size_t i = 2; i < tokens.size(); ++i)
	{
		if (tokens[i].empty())
			continue;

		std::vector<std::string> fields = Split(tokens[i], ".");
		if (!fields.empty() && fields.back().empty())
			fields.pop_back();

		if (fields.size() < 10)
			continue;

		RaidPublishEntry entry;
		entry.RaidType = ParseInt(fields[0]);
		entry.MinLevel = ParseInt(fields[1]);
		entry.MaxLevel = ParseInt(fields[2]);
		entry.LeaderName = fields[3];
		entry.LeaderLevel = ParseInt(fields[4]);
		entry.LeaderMorph = ParseInt(fields[5], -1);
		entry.LeaderClass = ParseInt(fields[6]);
		entry.LeaderGender = ParseInt(fields[7]);
		entry.MemberCount = ParseInt(fields[8]);
		entry.LeaderHeroLevel = ParseInt(fields[9]);
		page.Entries.push_back(std::move(entry));
	}

	return NormalizePublishPage(page);
}

RaidListPage RaidListManager::NormalizePage(const RaidListPage& Page)
{
	RaidListPage normalized = Page;
	const int maxEntries = GetMaxEntries(normalized.Header);
	if (static_cast<int>(normalized.Entries.size()) > maxEntries)
		normalized.Entries.resize(maxEntries);

	for (size_t i = 0; i < normalized.Entries.size(); ++i)
	{
		auto& entry = normalized.Entries[i];
		if (entry.Name.empty())
			entry.Name = "CustomRaid" + std::to_string(i + 1);

		if (entry.RaidId == 0)
			entry.RaidId = 9000000 + normalized.RaidType * 100 + static_cast<int>(i);
	}

	if (normalized.RowName.has_value())
	{
		for (auto& entry : normalized.Entries)
			entry.Name = normalized.RowName.value();
	}

	return normalized;
}

RaidPublishPage RaidListManager::NormalizePublishPage(const RaidPublishPage& Page)
{
	RaidPublishPage normalized = Page;

	for (size_t i = 0; i < normalized.Entries.size(); ++i)
	{
		auto& entry = normalized.Entries[i];
		if (entry.LeaderName.empty())
			entry.LeaderName = "RaidLeader" + std::to_string(i + 1);
	}

	return normalized;
}

std::string RaidListManager::SerializePacket(const RaidListPage& Page)
{
	const RaidListPage normalized = NormalizePage(Page);

	std::vector<std::string> tokens;
	tokens.reserve(4 + normalized.Entries.size());
	tokens.push_back(ToPacketHeader(normalized.Header));
	tokens.push_back(std::to_string(normalized.FilterStart));
	tokens.push_back(std::to_string(normalized.FilterEnd));
	tokens.push_back(std::to_string(normalized.RaidType));

	for (const auto& entry : normalized.Entries)
		tokens.push_back(ToEntryToken(entry));

	return Join(tokens, " ");
}

std::string RaidListManager::SerializePublishPacket(const RaidPublishPage& Page)
{
	const RaidPublishPage normalized = NormalizePublishPage(Page);

	std::vector<std::string> tokens;
	tokens.reserve(2 + normalized.Entries.size());
	tokens.push_back(ToPublishPacketHeader());
	tokens.push_back(std::to_string(normalized.Type));

	for (const auto& entry : normalized.Entries)
		tokens.push_back(ToPublishEntryToken(entry));

	return Join(tokens, " ");
}

void RaidListManager::queueInjectedPacket(const PageKey& Key, const std::string& Packet)
{
	std::lock_guard<std::mutex> lock(mutex);
	pendingInjectedPackets.push_back({ Key, Packet });
}

void RaidListManager::queueInjectedPublishPacket(const std::string& Packet)
{
	std::lock_guard<std::mutex> lock(mutex);
	pendingInjectedPublishPackets.push_back(Packet);
}

void RaidListManager::queueUiCapture(const PageKey& Key)
{
	std::lock_guard<std::mutex> lock(mutex);
	pendingUiActions.push_back({ PendingUiActionType::CaptureClientMetadata, Key });
}

void RaidListManager::queueUiApply(const PageKey& Key)
{
	std::lock_guard<std::mutex> lock(mutex);
	pendingUiActions.push_back({ PendingUiActionType::ApplyDisplayedMetadata, Key });
}

void RaidListManager::queuePublishUiApply(int Type)
{
	std::lock_guard<std::mutex> lock(mutex);
	pendingPublishUiApplies.push_back(Type);
}

bool RaidListManager::shouldIgnoreInjectedPacket(const std::string& Packet)
{
	const auto it = std::find(ignoredInjectedPackets.begin(), ignoredInjectedPackets.end(), Packet);
	if (it == ignoredInjectedPackets.end())
		return false;

	ignoredInjectedPackets.erase(it);
	return true;
}
