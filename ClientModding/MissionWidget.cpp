#include "MissionWidget.h"

#include "Api/DelphiClasses/ClassSearcher.h"
#include "Api/DelphiClasses/TEWCaptionBar.h"
#include "Api/DelphiClasses/TEWControlWidgetEX.h"
#include "Api/DelphiClasses/TEWCustomFormWidget.h"
#include "Api/DelphiClasses/TEWCustomPanelWidget.h"
#include "Api/DelphiClasses/TEWGraphicButtonWidget.h"
#include "Api/DelphiClasses/TEWLabel.h"
#include "Api/DelphiClasses/Helpers/ScrollBar.h"
#include "Api/DelphiClasses/TLBSWidget.h"
#include "Api/DelphiClasses/TNTCItemDataList.h"
#include "Api/DelphiClasses/TNTDragIconWidget.h"
#include "Api/DelphiClasses/TNTIconWidget.h"
#include "Api/Managers/PacketManager/PacketManager.h"
#include "MemoryHelper/HwndGetter.h"
#include "ItemImageIds.h"
#include "Utils/Logger.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <string_view>
#include <vector>
#include <cwctype>
#include <Windows.h>

namespace
{
	struct Margins
	{
		int16_t left;
		int16_t top;
		int16_t right;
		int16_t bottom;
	};

	struct PanelSkin
	{
		PictureView source;
		Margins margins;
	};

	constexpr std::string_view kRbr4Header = "rbr4";
	constexpr int32_t kPanelImageName = 0x5F000035;
	constexpr int32_t kCloseButtonImageName = 0x5F000039;
	constexpr int32_t kActionButtonImageName = 0x5F000040;
	constexpr int32_t kMissionArtImageName = 1593835577;
	constexpr int16_t kTextureSize = 512;
	constexpr int kWindowWidth = 431;
	constexpr int kWindowHeight = 460;
	constexpr int16_t kRemovedHeaderRowHeight = 26;
	constexpr int16_t kBodyContentVerticalOffset = (kRemovedHeaderRowHeight / 2) - 5;
	constexpr int16_t kDescriptionVisibleLineCount = 6;
	constexpr int16_t kDescriptionTextWidthPx = 242;
	constexpr int16_t kDescriptionScrollBarWidth = 17;
	constexpr size_t kRewardTopSlotCount = 5;
	constexpr size_t kRewardSpecialSlotCount = 2;
	constexpr size_t kRewardBonusSlotCount = 3;
	constexpr size_t kRewardValueTokenCount = (kRewardTopSlotCount + kRewardSpecialSlotCount + kRewardBonusSlotCount) * 2;
	constexpr std::string_view kLoserModeButtonPacket = "mission_loser_mode";
	constexpr std::string_view kStartButtonPacket = "mission_start";
	constexpr std::string_view kRecordButtonPacket = "mission_record";

	const PanelSkin kBodyPanel{ PictureView(432, 480, 45, 31), Margins{ 14, 8, 12, 11 } };
	const PanelSkin kHeaderTextStrip{ PictureView(479, 418, 27, 15), Margins{ 7, 6, 7, 5 } };
	const PanelSkin kDescriptionPanel{ PictureView(434, 343, 34, 24), Margins{ 10, 9, 9, 7 } };
	const PanelSkin kProgressStrip{ PictureView(479, 418, 27, 15), Margins{ 7, 6, 7, 5 } };
	const PanelSkin kMissionTypeStrip{ PictureView(478, 483, 18, 13), Margins{ 5, 5, 5, 5 } };
	const PanelSkin kRewardTopPanel{ PictureView(432, 434, 45, 21), Margins{ 14, 8, 12, 7 } };
	const PanelSkin kRewardCaptionPanel{ PictureView(432, 412, 45, 22), Margins{ 14, 9, 12, 8 } };
	const PanelSkin kRewardMiddlePanel{ PictureView(432, 456, 45, 22), Margins{ 14, 8, 12, 8 } };

	const std::array<PictureView, 3> kCloseButtonViews{
		PictureView(279, 1, 20, 21),
		PictureView(301, 1, 20, 21),
		PictureView(323, 1, 20, 21),
	};

	const std::array<PictureView, 3> kPrimaryActionButtonViews{
		PictureView(152, 164, 113, 38),
		PictureView(266, 164, 113, 38),
		PictureView(380, 164, 113, 38),
	};

	const std::array<PictureView, 3> kWideActionButtonViews{
		PictureView(264, 118, 138, 38),
		PictureView(264, 157, 138, 38),
		PictureView(264, 196, 138, 38),
	};

	const std::array<PictureView, 3> kNarrowActionButtonViews{
		PictureView(1, 300, 113, 38),
		PictureView(1, 339, 113, 38),
		PictureView(115, 300, 113, 38),
	};

	const PictureView kTopFrameView(1, 410, 429, 50);
	const PictureView kProgressLeftView(376, 258, 58, 15);
	const PictureView kMissionArtView(1, 126, 111, 118);
	const PictureView kRewardTopCaptionView(362, 235, 93, 20);
	const PictureView kRewardMiddleLeftCaptionView(265, 256, 52, 20);
	const PictureView kRewardMiddleRightCaptionView(320, 256, 54, 20);
	const PictureView kRewardIconFrameView(432, 368, 42, 42);
	const PictureView kActionPanelView(1, 461, 427, 50);

	MissionWidget* gMissionWidgetInstance = nullptr;
	uint32_t gMissionRewardRightClickLastHandledTick = 0;
	static constexpr uintptr_t kFnLookupItemDataByVnumPrimary = 0x004D2714;
	static constexpr uintptr_t kItemDBGlobalAddrPrimary = 0x00788A34;
	static constexpr uintptr_t kFnLookupItemDataByVnumEInfo = 0x004D26E8;
	static constexpr uintptr_t kItemDBGlobalAddrEInfo = 0x00787A34;
	static constexpr uintptr_t kProtoNotFoundSentinel = 0x00782890;

	void __fastcall onMissionWidgetCloseClicked()
	{
		if (gMissionWidgetInstance != nullptr)
			gMissionWidgetInstance->Hide();
	}

	void __fastcall onMissionWidgetPrimaryActionClicked()
	{
		if (gMissionWidgetInstance != nullptr)
			gMissionWidgetInstance->HandleLoserModeClicked();
	}

	void __fastcall onMissionWidgetSecondaryWideClicked()
	{
		if (gMissionWidgetInstance != nullptr)
			gMissionWidgetInstance->HandleStartClicked();
	}

	void __fastcall onMissionWidgetSecondaryNarrowClicked()
	{
		if (gMissionWidgetInstance != nullptr)
			gMissionWidgetInstance->HandleRecordClicked();
	}

	static __declspec(noinline) void* __cdecl callLookupItemDataByVnumRaw(
		uintptr_t fn,
		uintptr_t listObj,
		int32_t vnum) noexcept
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

	static void* tryLookupItemProtoFromGlobal(
		uintptr_t globalAddr,
		uintptr_t fn,
		int32_t vnum,
		uintptr_t* outGlobalP1 = nullptr,
		uintptr_t* outListObj = nullptr) noexcept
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

	static void* lookupItemProto(int16_t vnum) noexcept
	{
		__try
		{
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
					return proto;
			}

			void* proto = tryLookupItemProtoFromGlobal(
				kItemDBGlobalAddrPrimary,
				kFnLookupItemDataByVnumPrimary,
				static_cast<int32_t>(vnum));
			if (proto != nullptr)
				return proto;

			return tryLookupItemProtoFromGlobal(
				kItemDBGlobalAddrEInfo,
				kFnLookupItemDataByVnumEInfo,
				static_cast<int32_t>(vnum));
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			return nullptr;
		}
	}

	static bool isNativeItemInfoRejectedSlotType(int16_t slotType) noexcept
	{
		return slotType == 0 || slotType == 10 || slotType == 18 || slotType == 30;
	}

	static bool usesSubtypeDrivenRewardInfoRoute(int16_t slotType) noexcept
	{
		return static_cast<uint8_t>(slotType & 0x00FF) == 0x13;
	}

	static int16_t getRewardRouteSubTypeForSlot(int flatIndex) noexcept
	{
		return static_cast<int16_t>(flatIndex + 1);
	}

	int borderWidth(const Border& border) noexcept
	{
		return border.botRightX - border.topLeftX;
	}

	int borderHeight(const Border& border) noexcept
	{
		return border.botRightY - border.topLeftY;
	}

	bool tryParseInt(std::string_view token, int& outValue)
	{
		if (token.empty())
			return false;

		try
		{
			size_t consumed = 0;
			const std::string owned(token);
			outValue = std::stoi(owned, &consumed, 10);
			return consumed == owned.size();
		}
		catch (...)
		{
			return false;
		}
	}

	bool readField(std::string_view packet, size_t& cursor, std::string_view& outField)
	{
		while (cursor < packet.size() && packet[cursor] == ' ')
			++cursor;
		if (cursor >= packet.size())
			return false;

		const size_t end = packet.find(' ', cursor);
		if (end == std::string_view::npos)
		{
			outField = packet.substr(cursor);
			cursor = packet.size();
			return true;
		}

		outField = packet.substr(cursor, end - cursor);
		cursor = end + 1;
		return true;
	}

	std::string normalizeMissionText(std::string_view text)
	{
		std::string normalized;
		normalized.reserve(text.size());

		for (size_t i = 0; i < text.size(); ++i)
		{
			if (text[i] == '\\' && (i + 1) < text.size())
			{
				if (text[i + 1] == 'n')
				{
					normalized.push_back('\n');
					++i;
					continue;
				}

				if (text[i + 1] == 'r')
				{
					normalized.push_back('\n');
					++i;
					if ((i + 2) < text.size() && text[i + 1] == '\\' && text[i + 2] == 'n')
						i += 2;
					continue;
				}
			}

			if (text[i] == '\r')
			{
				normalized.push_back('\n');
				if ((i + 1) < text.size() && text[i + 1] == '\n')
					++i;
				continue;
			}

			normalized.push_back(text[i]);
		}

		if (normalized.empty())
			normalized = "Mission";
		return normalized;
	}

	std::vector<std::string> splitMissionLines(const std::string& text)
	{
		std::vector<std::string> lines;
		size_t start = 0;
		while (start <= text.size())
		{
			const size_t newline = text.find('\n', start);
			if (newline == std::string::npos)
			{
				lines.emplace_back(text.substr(start));
				break;
			}

			lines.emplace_back(text.substr(start, newline - start));
			start = newline + 1;
		}

		if (lines.empty())
			lines.emplace_back("Mission");
		return lines;
	}

	void splitMissionText(
		const std::string& text,
		std::string& outTitle,
		std::string& outBody,
		std::string& outFooter)
	{
		const std::vector<std::string> lines = splitMissionLines(text);
		if (lines.empty())
		{
			outTitle = "Mission";
			outBody.clear();
			outFooter.clear();
			return;
		}

		outTitle = lines.front();
		if (lines.size() == 1)
		{
			outBody.clear();
			outFooter.clear();
			return;
		}
		outFooter = lines.back();
		outBody.clear();
		for (size_t i = 1; i + 1 < lines.size(); ++i)
		{
			if (!outBody.empty())
				outBody.push_back('\n');
			outBody.append(lines[i]);
		}
	}

	std::wstring widenBestEffort(const std::string& text)
	{
		if (text.empty())
			return L"";

		auto convert = [&text](UINT codePage, DWORD flags)
		{
			const int required = MultiByteToWideChar(codePage, flags, text.c_str(), -1, nullptr, 0);
			if (required <= 1)
				return std::wstring();

			std::wstring out(static_cast<size_t>(required - 1), L'\0');
			if (MultiByteToWideChar(codePage, flags, text.c_str(), -1, out.data(), required) <= 0)
				return std::wstring();
			return out;
		};

		std::wstring utf8 = convert(CP_UTF8, MB_ERR_INVALID_CHARS);
		if (!utf8.empty())
			return utf8;
		return convert(CP_ACP, 0);
	}

	std::wstring trimWhitespace(std::wstring_view text)
	{
		size_t start = 0;
		while (start < text.size() && std::iswspace(text[start]))
			++start;

		size_t end = text.size();
		while (end > start && std::iswspace(text[end - 1]))
			--end;

		return std::wstring(text.substr(start, end - start));
	}

	std::wstring formatLevelRangeText(int minimumLevel, int maximumLevel)
	{
		if (minimumLevel <= 0 && maximumLevel <= 0)
			return L"";

		if (minimumLevel <= 0)
			minimumLevel = 1;

		if (maximumLevel > 0 && maximumLevel < minimumLevel)
			std::swap(minimumLevel, maximumLevel);

		if (maximumLevel <= 0 || minimumLevel == maximumLevel)
			return L"Lv. " + std::to_wstring(minimumLevel);

		return L"Lv. " + std::to_wstring(minimumLevel) + L"~" + std::to_wstring(maximumLevel);
	}

	std::wstring formatRequiredItemCountText(int requiredItemVnum, int requiredItemCount)
	{
		if (requiredItemVnum <= 0)
			return L"";

		return L"x " + std::to_wstring((std::max)(0, requiredItemCount));
	}

	template<typename RewardEntryT>
	std::wstring formatRewardCountText(const RewardEntryT& reward)
	{
		if (reward.vnum <= 0 || reward.count <= 0)
			return L"";

		return std::to_wstring(reward.count);
	}

	int measureTextWidthPx(std::wstring_view text) noexcept
	{
		if (text.empty())
			return 0;

		HDC dc = GetDC(nullptr);
		if (dc == nullptr)
			return static_cast<int>(text.size()) * 6;

		HGDIOBJ font = GetStockObject(DEFAULT_GUI_FONT);
		HGDIOBJ previous = SelectObject(dc, font);
		SIZE size{};
		const BOOL ok = GetTextExtentPoint32W(dc, text.data(), static_cast<int>(text.size()), &size);
		if (previous != nullptr)
			SelectObject(dc, previous);
		ReleaseDC(nullptr, dc);
		if (!ok)
			return static_cast<int>(text.size()) * 6;
		return size.cx;
	}

	std::vector<std::wstring> wrapParagraph(std::wstring_view paragraph, int maxWidthPx)
	{
		std::vector<std::wstring> lines;
		if (paragraph.empty())
		{
			lines.emplace_back();
			return lines;
		}

		size_t cursor = 0;
		while (cursor < paragraph.size())
		{
			while (cursor < paragraph.size() && paragraph[cursor] == L' ')
				++cursor;
			if (cursor >= paragraph.size())
				break;

			std::wstring_view remaining = paragraph.substr(cursor);
			if (measureTextWidthPx(remaining) <= maxWidthPx)
			{
				lines.push_back(trimWhitespace(remaining));
				break;
			}

			size_t low = 1;
			size_t high = remaining.size();
			size_t best = 1;
			while (low <= high)
			{
				const size_t mid = low + ((high - low) / 2);
				if (measureTextWidthPx(remaining.substr(0, mid)) <= maxWidthPx)
				{
					best = mid;
					low = mid + 1;
				}
				else
				{
					if (mid == 0)
						break;
					high = mid - 1;
				}
			}

			size_t split = best;
			const size_t lastSpace = remaining.substr(0, best).find_last_of(L' ');
			if (lastSpace != std::wstring_view::npos && lastSpace > 0)
				split = lastSpace;

			lines.push_back(trimWhitespace(remaining.substr(0, split)));
			cursor += split;
		}

		if (lines.empty())
			lines.emplace_back();
		return lines;
	}

	std::vector<std::wstring> wrapMissionDescription(std::wstring_view text, int maxWidthPx)
	{
		std::vector<std::wstring> lines;
		size_t start = 0;

		while (start <= text.size())
		{
			const size_t end = text.find(L'\n', start);
			const std::wstring_view paragraph = end == std::wstring::npos
				? text.substr(start)
				: text.substr(start, end - start);

			std::vector<std::wstring> wrapped = wrapParagraph(paragraph, maxWidthPx);
			lines.insert(lines.end(), wrapped.begin(), wrapped.end());

			if (end == std::wstring::npos)
				break;
			start = end + 1;
		}

		if (lines.empty())
			lines.emplace_back();
		return lines;
	}

	Bgra makeBgraRgb(uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha = 0xFF) noexcept
	{
		return Bgra(blue, green, red, alpha);
	}

	wchar_t* storeDelphiWideText(std::vector<uint8_t>& storage, std::wstring_view text)
	{
		const uint32_t byteLength = static_cast<uint32_t>(text.size() * sizeof(wchar_t));
		storage.resize(sizeof(uint32_t) * 2 + byteLength + sizeof(wchar_t));

		const uint32_t refCount = 1;
		std::memcpy(storage.data(), &refCount, sizeof(refCount));
		std::memcpy(storage.data() + sizeof(uint32_t), &byteLength, sizeof(byteLength));
		if (byteLength > 0)
			std::memcpy(storage.data() + (sizeof(uint32_t) * 2), text.data(), byteLength);

		std::memset(storage.data() + (sizeof(uint32_t) * 2) + byteLength, 0, sizeof(wchar_t));
		return reinterpret_cast<wchar_t*>(storage.data() + (sizeof(uint32_t) * 2));
	}

	ImageData makeImageData(int32_t imageName, const std::vector<PictureView>& views)
	{
		return ImageData(imageName, kTextureSize, kTextureSize, new PictureDisplayer(views));
	}

	ImageData makeSingleViewImage(int32_t imageName, const PictureView& view)
	{
		return makeImageData(imageName, { view });
	}

	std::vector<PictureView> buildNineSliceViews(const PictureView& source, const Margins& margins)
	{
		const int16_t middleWidth = static_cast<int16_t>((std::max)(0, source.width - margins.left - margins.right));
		const int16_t middleHeight = static_cast<int16_t>((std::max)(0, source.length - margins.top - margins.bottom));
		const int16_t middleX = static_cast<int16_t>(source.topLeftX + margins.left);
		const int16_t middleY = static_cast<int16_t>(source.topLeftY + margins.top);
		const int16_t rightX = static_cast<int16_t>(source.topLeftX + source.width - margins.right);
		const int16_t bottomY = static_cast<int16_t>(source.topLeftY + source.length - margins.bottom);

		return {
			PictureView(middleX, middleY, middleWidth, middleHeight),
			PictureView(source.topLeftX, source.topLeftY, margins.left, margins.top),
			PictureView(middleX, source.topLeftY, middleWidth, margins.top),
			PictureView(rightX, source.topLeftY, margins.right, margins.top),
			PictureView(rightX, middleY, margins.right, middleHeight),
			PictureView(rightX, bottomY, margins.right, margins.bottom),
			PictureView(middleX, bottomY, middleWidth, margins.bottom),
			PictureView(source.topLeftX, bottomY, margins.left, margins.bottom),
			PictureView(source.topLeftX, middleY, margins.left, middleHeight),
		};
	}

	ImagePadding buildNineSlicePadding(const Border& border, const Margins& margins)
	{
		const int16_t middleWidth = static_cast<int16_t>((std::max)(0, borderWidth(border) - margins.left - margins.right));
		const int16_t middleHeight = static_cast<int16_t>((std::max)(0, borderHeight(border) - margins.top - margins.bottom));
		return ImagePadding(
			margins.left,
			middleWidth,
			margins.right,
			margins.top,
			middleHeight,
			margins.bottom);
	}

	ImageData makePanelImageData(int32_t imageName, const PanelSkin& skin)
	{
		return makeImageData(imageName, buildNineSliceViews(skin.source, skin.margins));
	}

	void suppressPanelBackground(TEWCustomPanelWidget* panel) noexcept
	{
		if (panel == nullptr)
			return;

		panel->setWidgetBgra(makeBgraRgb(0, 0, 0, 0));
		panel->setPanelFillColor(makeBgraRgb(0, 0, 0, 0));
		panel->setPanelBorderColor(makeBgraRgb(0, 0, 0, 0));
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

	bool belongsToSubtree(const TLBSWidget* widget, const TLBSWidget* subtreeRoot) noexcept
	{
		const TLBSWidget* current = widget;
		while (current != nullptr)
		{
			if (current == subtreeRoot)
				return true;
			current = current->getParent();
		}
		return false;
	}

	void copyIconVisualStyle(TNTIconWidget* dst, TNTIconWidget* src) noexcept
	{
		if (dst == nullptr || src == nullptr)
			return;

		dst->setImageData(src->getImageData());

		auto* d = reinterpret_cast<uint8_t*>(dst);
		auto* s = reinterpret_cast<uint8_t*>(src);
		d[0x78] = s[0x78];
		d[0x8C] = s[0x8C];
		d[0x8D] = s[0x8D];
		d[0xA8] = s[0xA8];
		d[0xA9] = s[0xA9];
		d[0xAA] = s[0xAA];
		d[0xAB] = s[0xAB];
	}

	bool bootstrapIconVisualStyleFromLiveTree(
		TLBSWidget* searchRoot,
		TLBSWidget* ownedRoot,
		TNTIconWidget* target) noexcept
	{
		if (searchRoot == nullptr || target == nullptr)
			return false;

		static const uint32_t iconVtable = static_cast<uint32_t>(
			ClassSearcher::GetClassInfoFromName("TNTIconWidget").GetVTable());

		std::vector<TLBSWidget*> iconMatches;
		collectWidgetsByVtableRecursive(searchRoot, iconVtable, iconMatches);

		for (TLBSWidget* match : iconMatches)
		{
			if (match == nullptr || match == target || belongsToSubtree(match, ownedRoot))
				continue;

			auto* source = reinterpret_cast<TNTIconWidget*>(match);
			if (source->getImageData() == ImageData())
				continue;

			copyIconVisualStyle(target, source);
			return true;
		}

		Logger::Error("Mission icon visual style source not found");
		return false;
	}

	TEWControlWidgetEX* createImageControl(
		TLBSWidget* parent,
		const Border& border,
		int32_t imageName,
		const PictureView& view,
		Bgra color = makeBgraRgb(255, 255, 255)) noexcept
	{
		auto* control = new TEWControlWidgetEX(parent, border, color, makeSingleViewImage(imageName, view));
		parent->addWidget(control);
		control->setVisible(true);
		return control;
	}

	TEWCustomPanelWidget* createPanel(
		TLBSWidget* parent,
		const Border& border,
		const PanelSkin& skin,
		int32_t imageName = kPanelImageName) noexcept
	{
		auto* panel = new TEWCustomPanelWidget(
			parent,
			border,
			makePanelImageData(imageName, skin),
			buildNineSlicePadding(border, skin.margins));
		parent->addWidget(panel);
		panel->setVisible(true);
		return panel;
	}

	TEWGraphicButtonWidget* createButton(
		TLBSWidget* parent,
		const Border& border,
		int32_t imageName,
		const std::array<PictureView, 3>& states,
		Callback callback,
		char buttonStyle) noexcept
	{
		auto* button = new TEWGraphicButtonWidget(
			parent,
			border,
			makeBgraRgb(255, 255, 255),
			makeImageData(imageName, { states.begin(), states.end() }),
			ImagePadding(),
			callback,
			buttonStyle,
			static_cast<int8_t>(states.size()));
		parent->addWidget(button);
		button->setHandlingClick(true);
		button->setVisible(true);
		return button;
	}

	TNTIconWidget* createIconWidget(TLBSWidget* parent, const Border& border) noexcept
	{
		auto* icon = new TNTIconWidget(parent, border, 0, 0);
		parent->addWidget(icon);
		icon->setVisible(true);
		icon->setIconProperties(nullptr);
		icon->setWidgetBgra(makeBgraRgb(255, 255, 255));
		return icon;
	}

	void createIconFrame(TLBSWidget* parent, const Border& border)
	{
		(void)createImageControl(parent, border, kPanelImageName, kRewardIconFrameView);
	}

	IconProperties* buildArkStyleItemIconProperties(int16_t vnum) noexcept
	{
		if (vnum <= 0)
			return nullptr;

		const int16_t imageId = ItemData::GetImageId(vnum);
		const int16_t displayId = imageId != 0 ? imageId : vnum;

		auto* iconProperties = new IconProperties();
		std::memset(iconProperties, 0, sizeof(IconProperties));
		iconProperties->setImageId(displayId);
		iconProperties->setType(1);
		*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(iconProperties) + 0x0E) = -1;
		*reinterpret_cast<int16_t*>(reinterpret_cast<uint8_t*>(iconProperties) + 0x20) = -1;
		*reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(iconProperties) + 0x08) = lookupItemProto(vnum);
		return iconProperties;
	}

	void setIconFromVnum(TNTIconWidget* icon, int16_t vnum) noexcept
	{
		if (icon == nullptr)
			return;

		icon->setIconProperties(buildArkStyleItemIconProperties(vnum));
	}

	TEWLabel* createLabel(
		TLBSWidget* parent,
		const Border& border,
		const TextStyle& style,
		int16_t lineHeight) noexcept
	{
		auto* label = new TEWLabel(
			parent,
			border,
			style,
			TextPosition(
				0,
				0,
				static_cast<int16_t>((std::max)(1, borderWidth(border))),
				lineHeight,
				new WString(L""),
				true));
		parent->addWidget(label);
		label->setVisible(true);
		return label;
	}

	TEWLabel* createRewardCountLabel(TNTIconWidget* parent) noexcept
	{
		if (parent == nullptr)
			return nullptr;

		auto* label = createLabel(
			parent,
			Border(4, 28, 34, 12),
			TextStyle(
				1,
				TextShadowOrientation::ShadowBottomRight,
				makeBgraRgb(255, 255, 255),
				makeBgraRgb(0, 0, 0),
				TextAlignment::CenteredRight),
			11);
		label->setPxPerLine(34);
		label->setVisible(false);
		return label;
	}

	template<typename RewardEntryT>
	void applyRewardEntry(
		TNTDragIconWidget* icon,
		TEWLabel* countLabel,
		std::vector<uint8_t>& countStorage,
		const RewardEntryT& reward) noexcept
	{
		if (icon == nullptr)
			return;

		if (reward.vnum > 0)
		{
			setIconFromVnum(icon, static_cast<int16_t>(reward.vnum));
			icon->setHandlingClick(true);
		}
		else
		{
			icon->setIconProperties(nullptr);
			icon->setHandlingClick(false);
		}

		if (countLabel != nullptr)
		{
			const std::wstring countText = formatRewardCountText(reward);
			countLabel->setText(storeDelphiWideText(countStorage, countText));
			countLabel->setVisible(!countText.empty());
		}
	}
}

bool MissionWidget::Initialize(TLBSWidget* parent, PacketManager* packetManager)
{
	if (parent == nullptr)
		return false;

	packetManager_ = packetManager;
	requestedParent_ = parent;
	widgetParent_ = parent;
	gMissionWidgetInstance = this;
	return true;
}

void MissionWidget::EnqueueCustomPacket(const std::string& packet)
{
	PendingMissionUpdate update;
	if (!TryParseCustomPacket(packet, update))
	{
		Logger::Error("Failed translating custom mission packet");
		return;
	}

	std::lock_guard<std::mutex> lock(pendingMutex_);
	pendingUpdates_.push_back(std::move(update));
}

void MissionWidget::HandleLoserModeClicked()
{
	sendConfiguredPacket(kLoserModeButtonPacket);
}

void MissionWidget::HandleStartClicked()
{
	sendConfiguredPacket(kStartButtonPacket);
}

void MissionWidget::HandleRecordClicked()
{
	sendConfiguredPacket(kRecordButtonPacket);
}

void MissionWidget::Tick()
{
	updateEscapeActivation();
	tickRewardSlotRightClick();

	std::vector<PendingMissionUpdate> pending;
	{
		std::lock_guard<std::mutex> lock(pendingMutex_);
		if (pendingUpdates_.empty())
			return;
		pending.swap(pendingUpdates_);
	}

	if (!ensureWidget())
	{
		Logger::Error("ensureWidget() failed while processing queued mission update(s)");
		std::lock_guard<std::mutex> lock(pendingMutex_);
		pendingUpdates_.insert(
			pendingUpdates_.begin(),
			std::make_move_iterator(pending.begin()),
			std::make_move_iterator(pending.end()));
		return;
	}

	for (const PendingMissionUpdate& update : pending)
		applyUpdate(update);
}

void MissionWidget::Hide()
{
	if (widget_ != nullptr)
		widget_->setVisible(false);

	escapeArmed_ = false;
}

bool MissionWidget::IsVisible() const noexcept
{
	return widget_ != nullptr && widget_->isVisible();
}

void MissionWidget::sendConfiguredPacket(std::string_view packet) const
{
	if (packetManager_ == nullptr || packet.empty())
		return;

	packetManager_->Send(std::string(packet));
}

bool MissionWidget::ShouldCloseOnEscape() const noexcept
{
	if (!IsVisible() || widget_ == nullptr || widgetParent_ == nullptr)
		return false;

	if (isOnlyVisibleSavedWindow())
		return true;

	return escapeArmed_ && isFrontmostSavedWindow();
}

bool MissionWidget::ensureWidget()
{
	if (widget_ != nullptr)
		return true;

	if (widgetParent_ == nullptr)
		widgetParent_ = requestedParent_;

	if (widgetParent_ == nullptr)
		return false;

	return createWidgetTree();
}

bool MissionWidget::createWidgetTree()
{
	if (widget_ != nullptr)
		return true;

	widget_ = new TEWCustomFormWidget(widgetParent_, Border(0, 0, kWindowWidth, kWindowHeight), ImageData(), ImagePadding());
	widgetParent_->addWidget(widget_);
	widget_->setMovable(true);
	widget_->setLockPositionToScreen(true);
	widget_->setLockMargin(1);
	widget_->setHandlingClick(true);
	widget_->shouldSavePosition(true);
	suppressPanelBackground(widget_);
	widget_->setVisible(false);
	centerInParent();

	auto* captionBar = new TEWCaptionBar(
		widget_,
		Border(2, 2, 396, 33),
		makeBgraRgb(0, 0, 0, 0),
		TextStyle(2, TextShadowOrientation::ShadowNone, makeBgraRgb(255, 255, 255), makeBgraRgb(0, 0, 0), TextAlignment::CenteredLeft),
		TextPosition(8, 7, 300, 21, new WString(L""), true));
	widget_->addWidget(captionBar);
	captionBar->setWidgetBgra(makeBgraRgb(0, 0, 0, 0));
	captionBar->setVisible(true);

	(void)createImageControl(widget_, Border(1, 1, 429, 50), kPanelImageName, kTopFrameView);
	closeButton_ = createButton(
		widget_,
		Border(402, 16, 20, 21),
		kCloseButtonImageName,
		kCloseButtonViews,
		Callback(onMissionWidgetCloseClicked, 0),
		2);

	bodyPanel_ = createPanel(widget_, Border(3, 50, 425, 242), kBodyPanel);
	sideIcon_ = createIconWidget(widget_, Border(121, static_cast<int16_t>(62 + kBodyContentVerticalOffset), 14, 14));
	(void)createPanel(widget_, Border(134, static_cast<int16_t>(85 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 288, 32), kHeaderTextStrip);
	(void)createPanel(widget_, Border(135, static_cast<int16_t>(117 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 286, 106), kDescriptionPanel);
	missionTypeIcon_ = createImageControl(widget_, Border(9, static_cast<int16_t>(85 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 124, 173), kMissionArtImageName, kMissionArtView);

	(void)createPanel(widget_, Border(135, static_cast<int16_t>(225 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 89, 33), kProgressStrip);
	(void)createImageControl(widget_, Border(149, static_cast<int16_t>(234 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 58, 15), kPanelImageName, kProgressLeftView);
	(void)createPanel(widget_, Border(224, static_cast<int16_t>(225 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 197, 32), kMissionTypeStrip);
	progressStatusIcon_ = createIconWidget(
		widget_,
		Border(336, static_cast<int16_t>(231 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 20, 20));
	(void)bootstrapIconVisualStyleFromLiveTree(widgetParent_, widget_, progressStatusIcon_);
	progressStatusIcon_->setResized(true);
	(void)createPanel(widget_, Border(9, static_cast<int16_t>(262 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 412, 23), kMissionTypeStrip);

	rewardPanelTop_ = createPanel(widget_, Border(3, 293, 425, 56), kRewardTopPanel);
	(void)createPanel(rewardPanelTop_, Border(7, 7, 122, 42), kRewardCaptionPanel);
	(void)createImageControl(rewardPanelTop_, Border(20, 20, 93, 20), kPanelImageName, kRewardTopCaptionView);

	rewardPanelMiddle_ = createPanel(widget_, Border(3, 350, 425, 56), kRewardMiddlePanel);
	(void)createPanel(rewardPanelMiddle_, Border(7, 7, 71, 42), kRewardCaptionPanel);
	(void)createImageControl(rewardPanelMiddle_, Border(16, 19, 52, 20), kPanelImageName, kRewardMiddleLeftCaptionView);
	(void)createPanel(rewardPanelMiddle_, Border(194, 7, 71, 42), kRewardCaptionPanel);
	(void)createImageControl(rewardPanelMiddle_, Border(202, 19, 54, 20), kPanelImageName, kRewardMiddleRightCaptionView);

	actionPanelBottom_ = new TEWCustomPanelWidget(widget_, Border(2, 407, 427, 50), ImageData(), ImagePadding());
	widget_->addWidget(actionPanelBottom_);
	actionPanelBottom_->setHandlingClick(true);
	suppressPanelBackground(actionPanelBottom_);
	actionPanelBottom_->setVisible(true);
	(void)createImageControl(actionPanelBottom_, Border(0, 0, 427, 50), kPanelImageName, kActionPanelView);

	primaryActionButton_ = createButton(
		actionPanelBottom_,
		Border(6, 8, 113, 38),
		kActionButtonImageName,
		kPrimaryActionButtonViews,
		Callback(onMissionWidgetPrimaryActionClicked, 0),
		2);
	secondaryActionButtons_[0] = createButton(
		actionPanelBottom_,
		Border(144, 8, 138, 38),
		kPanelImageName,
		kWideActionButtonViews,
		Callback(onMissionWidgetSecondaryWideClicked, 0),
		2);
	secondaryActionButtons_[1] = createButton(
		actionPanelBottom_,
		Border(308, 8, 113, 38),
		kPanelImageName,
		kNarrowActionButtonViews,
		Callback(onMissionWidgetSecondaryNarrowClicked, 0),
		2);

	descriptionScrollBar_ = new ScrollBar(
		widget_,
		Border(401, static_cast<int16_t>(118 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), kDescriptionScrollBarWidth, 102),
		[this](int16_t index)
		{
			descriptionFirstVisibleLine_ = (std::max)(static_cast<int16_t>(0), index);
			refreshDescriptionViewport();
		},
		kDescriptionVisibleLineCount);

	const TextStyle summaryStyle(
		12,
		TextShadowOrientation::ShadowAll,
		makeBgraRgb(255, 228, 0),
		makeBgraRgb(0, 0, 0),
		TextAlignment::CenteredLeft);
	const TextStyle titleStyle(
		2,
		TextShadowOrientation::ShadowAll,
		makeBgraRgb(255, 255, 255),
		makeBgraRgb(0, 0, 0),
		TextAlignment::CenteredLeft);
	const TextStyle bodyStyle(
		2,
		TextShadowOrientation::ShadowNone,
		makeBgraRgb(255, 255, 255),
		makeBgraRgb(0, 0, 0),
		TextAlignment::TopLeft);
	const TextStyle blackStyle(
		2,
		TextShadowOrientation::ShadowNone,
		makeBgraRgb(0, 0, 0),
		makeBgraRgb(0, 0, 0),
		TextAlignment::CenteredCentered);
	const TextStyle footerStyle(
		2,
		TextShadowOrientation::ShadowAll,
		makeBgraRgb(255, 255, 255),
		makeBgraRgb(0, 0, 0),
		TextAlignment::CenteredCentered);

	summaryLabel_ = createLabel(widget_, Border(139, 61, 279, 16), summaryStyle, 15);
	headerLabel_ = createLabel(widget_, Border(142, static_cast<int16_t>(89 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 270, 21), titleStyle, 16);
	headerLabel_->getTextPosition().setX(8);
	headerLabel_->getTextPosition().setY(4);
	headerLabel_->setPxPerLine(252);
	descriptionLabel_ = createLabel(widget_, Border(140, static_cast<int16_t>(122 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 260, 95), bodyStyle, 15);
	descriptionLabel_->getTextPosition().setX(6);
	descriptionLabel_->setPxPerLine(kDescriptionTextWidthPx);
	progressRangeLabel_ = createLabel(widget_, Border(224, static_cast<int16_t>(237 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 70, 12), blackStyle, 12);
	progressAmountLabel_ = createLabel(widget_, Border(361, static_cast<int16_t>(237 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 43, 12), blackStyle, 12);
	missionTypeLabel_ = createLabel(widget_, Border(15, static_cast<int16_t>(267 - kRemovedHeaderRowHeight + kBodyContentVerticalOffset), 399, 14), footerStyle, 14);

	for (size_t i = 0; i < 5; ++i)
	{
		const int16_t x = static_cast<int16_t>(142 + (47 * static_cast<int>(i)));
		createIconFrame(rewardPanelTop_, Border(x, 7, 42, 42));
		rewardIconsTop_[i] = createTopDragSlot(widget_, Border(static_cast<int16_t>(3 + x), 300, 42, 42));
		if (rewardIconsTop_[i] != nullptr)
		{
			rewardIconsTop_[i]->setAcceptDrop(false);
			rewardIconsTop_[i]->setDragEnabled(false);
			rewardIconsTop_[i]->setHandlingClick(true);
			rewardIconsTop_[i]->setCursor(Cursor::Hand, true);
			*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(rewardIconsTop_[i]) + 0xD2) = 0;
			*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(rewardIconsTop_[i]) + 0xD3) = 0;
		}
		rewardCountLabelsTop_[i] = createRewardCountLabel(rewardIconsTop_[i]);
	}

	for (size_t i = 0; i < 2; ++i)
	{
		const int16_t x = static_cast<int16_t>(85 + (49 * static_cast<int>(i)));
		createIconFrame(rewardPanelMiddle_, Border(x, 7, 42, 42));
		rewardIconsMiddleLeft_[i] = createTopDragSlot(widget_, Border(static_cast<int16_t>(3 + x), 357, 42, 42));
		if (rewardIconsMiddleLeft_[i] != nullptr)
		{
			rewardIconsMiddleLeft_[i]->setAcceptDrop(false);
			rewardIconsMiddleLeft_[i]->setDragEnabled(false);
			rewardIconsMiddleLeft_[i]->setHandlingClick(true);
			rewardIconsMiddleLeft_[i]->setCursor(Cursor::Hand, true);
			*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(rewardIconsMiddleLeft_[i]) + 0xD2) = 0;
			*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(rewardIconsMiddleLeft_[i]) + 0xD3) = 0;
		}
		rewardCountLabelsMiddleLeft_[i] = createRewardCountLabel(rewardIconsMiddleLeft_[i]);
	}

	for (size_t i = 0; i < 3; ++i)
	{
		const int16_t x = static_cast<int16_t>(272 + (49 * static_cast<int>(i)));
		createIconFrame(rewardPanelMiddle_, Border(x, 7, 42, 42));
		rewardIconsMiddleRight_[i] = createTopDragSlot(widget_, Border(static_cast<int16_t>(3 + x), 357, 42, 42));
		if (rewardIconsMiddleRight_[i] != nullptr)
		{
			rewardIconsMiddleRight_[i]->setAcceptDrop(false);
			rewardIconsMiddleRight_[i]->setDragEnabled(false);
			rewardIconsMiddleRight_[i]->setHandlingClick(true);
			rewardIconsMiddleRight_[i]->setCursor(Cursor::Hand, true);
			*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(rewardIconsMiddleRight_[i]) + 0xD2) = 0;
			*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(rewardIconsMiddleRight_[i]) + 0xD3) = 0;
		}
		rewardCountLabelsMiddleRight_[i] = createRewardCountLabel(rewardIconsMiddleRight_[i]);
	}

	rewardSlotVisualStyleCopied_ = false;
	rewardNativeInfoRoutingBootstrapped_ = false;

	resetDynamicState();
	return true;
}

void MissionWidget::applyUpdate(const PendingMissionUpdate& update)
{
	if (widget_ == nullptr)
		return;

	titleText_ = widenBestEffort(update.titleUtf8);
	if (titleText_.empty())
		titleText_ = L"Mission";

	descriptionFullText_ = widenBestEffort(update.bodyUtf8);
	descriptionWrappedLines_ = wrapMissionDescription(descriptionFullText_, kDescriptionTextWidthPx);
	descriptionFirstVisibleLine_ = 0;
	descriptionText_.clear();
	descriptionAnsiText_ = update.bodyUtf8;
	summaryText_.clear();
	missionTypeText_ = widenBestEffort(update.footerUtf8);
	if (missionTypeText_.empty())
		missionTypeText_ = L"Mission";
	progressRangeText_ = formatLevelRangeText(update.minimumLevel, update.maximumLevel);
	progressAmountText_ = formatRequiredItemCountText(update.requiredItemVnum, update.requiredItemCount);

	if (progressStatusIcon_ != nullptr)
	{
		if (progressStatusIcon_->getImageData() == ImageData())
			(void)bootstrapIconVisualStyleFromLiveTree(widgetParent_, widget_, progressStatusIcon_);
		progressStatusIcon_->setWidgetBgra(makeBgraRgb(255, 255, 255));
		progressStatusIcon_->setResized(true);
		progressStatusIcon_->setHandlingClick(false);

		if (update.requiredItemVnum > 0)
			setIconFromVnum(progressStatusIcon_, static_cast<int16_t>(update.requiredItemVnum));
		else
			progressStatusIcon_->setIconProperties(nullptr);
	}

	applyRewardSlotVisualStyleFromLiveTree();

	for (size_t i = 0; i < kRewardTopSlotCount; ++i)
	{
		applyRewardEntry(
			rewardIconsTop_[i],
			rewardCountLabelsTop_[i],
			rewardCountTextStorageTop_[i],
			update.topRewards[i]);
	}

	for (size_t i = 0; i < kRewardSpecialSlotCount; ++i)
	{
		applyRewardEntry(
			rewardIconsMiddleLeft_[i],
			rewardCountLabelsMiddleLeft_[i],
			rewardCountTextStorageMiddleLeft_[i],
			update.specialRewards[i]);
	}

	for (size_t i = 0; i < kRewardBonusSlotCount; ++i)
	{
		applyRewardEntry(
			rewardIconsMiddleRight_[i],
			rewardCountLabelsMiddleRight_[i],
			rewardCountTextStorageMiddleRight_[i],
			update.bonusRewards[i]);
	}

	escapeArmed_ = true;
	syncDynamicText();
	bringToFront();
	widget_->setVisible(true);
}

void MissionWidget::syncDynamicText()
{
	if (summaryLabel_ != nullptr)
	{
		summaryLabel_->setText(storeDelphiWideText(summaryTextStorage_, summaryText_));
		summaryLabel_->setVisible(!summaryText_.empty());
	}

	if (headerLabel_ != nullptr)
	{
		headerLabel_->setText(storeDelphiWideText(titleTextStorage_, titleText_));
		headerLabel_->setVisible(true);
	}

	if (descriptionLabel_ != nullptr)
	{
		refreshDescriptionViewport();
		descriptionLabel_->setVisible(true);
	}

	if (missionTypeLabel_ != nullptr)
	{
		missionTypeLabel_->setText(storeDelphiWideText(missionTypeTextStorage_, missionTypeText_));
		missionTypeLabel_->setVisible(true);
	}

	if (progressRangeLabel_ != nullptr)
	{
		progressRangeLabel_->setText(storeDelphiWideText(progressRangeTextStorage_, progressRangeText_));
		progressRangeLabel_->setVisible(!progressRangeText_.empty());
	}

	if (progressAmountLabel_ != nullptr)
	{
		progressAmountLabel_->setText(storeDelphiWideText(progressAmountTextStorage_, progressAmountText_));
		progressAmountLabel_->setVisible(!progressAmountText_.empty());
	}
}

void MissionWidget::refreshDescriptionViewport()
{
	if (descriptionLabel_ == nullptr)
		return;

	if (descriptionWrappedLines_.empty())
	{
		descriptionText_.clear();
		descriptionLabel_->setText(storeDelphiWideText(descriptionTextStorage_, descriptionText_));
		if (descriptionScrollBar_ != nullptr)
		{
			descriptionScrollBar_->SetCurrentItemsNumber(0);
			descriptionScrollBar_->SetCurrentIndex(0);
		}
		return;
	}

	const int totalLines = static_cast<int>(descriptionWrappedLines_.size());
	const int maxStart = (std::max)(0, totalLines - static_cast<int>(kDescriptionVisibleLineCount));
	if (descriptionFirstVisibleLine_ > maxStart)
		descriptionFirstVisibleLine_ = static_cast<int16_t>(maxStart);

	std::wstring visibleText;
	for (int i = 0; i < kDescriptionVisibleLineCount; ++i)
	{
		const int lineIndex = static_cast<int>(descriptionFirstVisibleLine_) + i;
		if (lineIndex >= totalLines)
			break;

		if (!visibleText.empty())
			visibleText.push_back(L'\n');
		visibleText.append(descriptionWrappedLines_[lineIndex]);
	}

	descriptionText_ = std::move(visibleText);
	descriptionLabel_->setText(storeDelphiWideText(descriptionTextStorage_, descriptionText_));

	if (descriptionScrollBar_ != nullptr)
	{
		descriptionScrollBar_->SetCurrentItemsNumber(static_cast<int16_t>(totalLines));
		descriptionScrollBar_->SetCurrentIndex(descriptionFirstVisibleLine_);
	}
}

void MissionWidget::resetDynamicState()
{
	titleText_ = L"Mission";
	summaryText_.clear();
	descriptionText_.clear();
	descriptionFullText_.clear();
	descriptionWrappedLines_.clear();
	descriptionFirstVisibleLine_ = 0;
	descriptionAnsiText_.clear();
	missionTypeText_ = L"Mission";
	progressRangeText_.clear();
	progressAmountText_.clear();
	escapeArmed_ = false;
	rewardRightClickWasDown_ = false;
	rewardRightClickLastHandledTick_ = 0;
	syncDynamicText();

	if (sideIcon_ != nullptr)
		sideIcon_->setIconProperties(nullptr);

	if (progressStatusIcon_ != nullptr)
	{
		progressStatusIcon_->setIconProperties(nullptr);
		progressStatusIcon_->setHandlingClick(false);
	}

	for (TNTIconWidget* icon : rewardIconsTop_)
	{
		if (icon != nullptr)
		{
			icon->setIconProperties(nullptr);
			icon->setHandlingClick(false);
		}
	}
	for (size_t i = 0; i < kRewardTopSlotCount; ++i)
	{
		TEWLabel* label = rewardCountLabelsTop_[i];
		if (label != nullptr)
		{
			label->setText(storeDelphiWideText(rewardCountTextStorageTop_[i], L""));
			label->setVisible(false);
		}
	}

	for (TNTIconWidget* icon : rewardIconsMiddleLeft_)
	{
		if (icon != nullptr)
		{
			icon->setIconProperties(nullptr);
			icon->setHandlingClick(false);
		}
	}
	for (size_t i = 0; i < kRewardSpecialSlotCount; ++i)
	{
		TEWLabel* label = rewardCountLabelsMiddleLeft_[i];
		if (label != nullptr)
		{
			label->setText(storeDelphiWideText(rewardCountTextStorageMiddleLeft_[i], L""));
			label->setVisible(false);
		}
	}

	for (TNTIconWidget* icon : rewardIconsMiddleRight_)
	{
		if (icon != nullptr)
		{
			icon->setIconProperties(nullptr);
			icon->setHandlingClick(false);
		}
	}
	for (size_t i = 0; i < kRewardBonusSlotCount; ++i)
	{
		TEWLabel* label = rewardCountLabelsMiddleRight_[i];
		if (label != nullptr)
		{
			label->setText(storeDelphiWideText(rewardCountTextStorageMiddleRight_[i], L""));
			label->setVisible(false);
		}
	}
}

void MissionWidget::tickRewardSlotRightClick() noexcept
{
	uint32_t nowMs = 0;
	if (!beginRightClickPress(
		rewardRightClickWasDown_,
		rewardRightClickLastHandledTick_,
		180u,
		&gMissionRewardRightClickLastHandledTick,
		220u,
		&nowMs))
	{
		return;
	}

	if (!IsVisible() || widget_ == nullptr)
		return;

	applyRewardSlotVisualStyleFromLiveTree();
	(void)bootstrapRewardSlotNativeInfoRouting();

	int flatIndex = 0;
	auto tryRow = [&](auto& slots) -> bool
	{
		for (auto* slot : slots)
		{
			if (slot == nullptr || slot->getIconProperties() == nullptr)
			{
				++flatIndex;
				continue;
			}

			int16_t localX = 0;
			int16_t localY = 0;
			if (!tryGetSlotLocalCursorPos(widget_, slot, localX, localY))
			{
				++flatIndex;
				continue;
			}

			IconProperties* icon = slot->getIconProperties();
			(void)syncRewardSlotRoutingFromInventoryMatch(slot, icon, flatIndex);

			const int16_t beforeType = slot->getSlotType();
			if (isNativeItemInfoRejectedSlotType(beforeType) &&
				!isNativeItemInfoRejectedSlotType(rewardNativeInfoSlotType_))
			{
				slot->setSlotType(rewardNativeInfoSlotType_);
				slot->setSlotSubType(rewardNativeInfoSlotSubType_);
				slot->setGridBehavior(rewardNativeInfoGridBehavior_);
			}

			if (usesSubtypeDrivenRewardInfoRoute(slot->getSlotType()))
			{
				const int16_t wantedSubType = getRewardRouteSubTypeForSlot(flatIndex);
				if (slot->getSlotSubType() <= 0)
					slot->setSlotSubType(wantedSubType);
				*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(slot) + 0xD3) = 0;

				if (icon != nullptr)
				{
					auto* iconRaw = reinterpret_cast<uint8_t*>(icon);
					if (iconRaw[0x10] == 3)
						iconRaw[0x10] = 1;
				}
			}

			const bool called = dispatchNativeDragSlotMouseEvent(
				slot,
				0x10,
				localX,
				localY,
				true);
			if (called)
			{
				rewardRightClickLastHandledTick_ = nowMs;
				gMissionRewardRightClickLastHandledTick = nowMs;
			}
			return true;
		}

		return false;
	};

	if (tryRow(rewardIconsTop_))
		return;
	if (tryRow(rewardIconsMiddleLeft_))
		return;
	(void)tryRow(rewardIconsMiddleRight_);
}

void MissionWidget::applyRewardSlotVisualStyleFromLiveTree() noexcept
{
	if (rewardSlotVisualStyleCopied_ || widgetParent_ == nullptr || widget_ == nullptr)
		return;

	const uint32_t dragVtable = static_cast<uint32_t>(
		ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable());
	const uint32_t coverVtable = static_cast<uint32_t>(
		ClassSearcher::GetClassInfoFromName("TNTCoverIcon").GetVTable());
	const uint32_t iconVtable = static_cast<uint32_t>(
		ClassSearcher::GetClassInfoFromName("TNTIconWidget").GetVTable());

	auto pickTemplateFromRoot = [this, dragVtable, coverVtable, iconVtable](TLBSWidget* root) -> TLBSWidget*
	{
		if (root == nullptr)
			return nullptr;

		std::vector<TLBSWidget*> dragMatches;
		std::vector<TLBSWidget*> coverMatches;
		std::vector<TLBSWidget*> iconMatches;
		collectWidgetsByVtableRecursive(root, dragVtable, dragMatches);
		collectWidgetsByVtableRecursive(root, coverVtable, coverMatches);
		collectWidgetsByVtableRecursive(root, iconVtable, iconMatches);

		auto pickFirstUsable = [this](const std::vector<TLBSWidget*>& matches) -> TLBSWidget*
		{
			for (TLBSWidget* match : matches)
			{
				if (match == nullptr || belongsToSubtree(match, widget_))
					continue;

				auto* source = reinterpret_cast<TNTIconWidget*>(match);
				if (source->getImageData() == ImageData())
					continue;

				return match;
			}
			return nullptr;
		};

		if (TLBSWidget* match = pickFirstUsable(dragMatches))
			return match;
		if (TLBSWidget* match = pickFirstUsable(coverMatches))
			return match;
		return pickFirstUsable(iconMatches);
	};

	TLBSWidget* templateWidget = nullptr;
	auto inventoryWidgets = widgetParent_->findClasses(std::string("TNTCharacterInventoryInfoWidget"));
	for (TLBSWidget* inventoryRoot : inventoryWidgets)
	{
		templateWidget = pickTemplateFromRoot(inventoryRoot);
		if (templateWidget != nullptr)
			break;
	}

	if (templateWidget == nullptr)
		templateWidget = pickTemplateFromRoot(widgetParent_);
	if (templateWidget == nullptr)
		return;

	auto* templateIcon = reinterpret_cast<TNTIconWidget*>(templateWidget);
	auto applyStyle = [templateIcon](TNTDragIconWidget* slot)
	{
		if (slot == nullptr)
			return;
		copyIconVisualStyle(slot, templateIcon);
		slot->setCursor(Cursor::Hand, true);
		slot->setVisible(true);
		slot->setWidgetBgra(makeBgraRgb(255, 255, 255));
		slot->setUseFilter(false);
	};

	for (auto* slot : rewardIconsTop_)
		applyStyle(slot);
	for (auto* slot : rewardIconsMiddleLeft_)
		applyStyle(slot);
	for (auto* slot : rewardIconsMiddleRight_)
		applyStyle(slot);

	rewardSlotVisualStyleCopied_ = true;
}

bool MissionWidget::bootstrapRewardSlotNativeInfoRouting() noexcept
{
	if (rewardNativeInfoRoutingBootstrapped_)
		return !isNativeItemInfoRejectedSlotType(rewardNativeInfoSlotType_);

	rewardNativeInfoRoutingBootstrapped_ = true;
	rewardNativeInfoSlotType_ = 0;
	rewardNativeInfoSlotSubType_ = 0;
	rewardNativeInfoGridBehavior_ = 0;

	if (widgetParent_ == nullptr)
		return false;

	const uint32_t dragVtable = static_cast<uint32_t>(
		ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable());
	if (dragVtable == 0)
		return false;

	auto adoptFromDragSlots = [this, dragVtable](const std::vector<TLBSWidget*>& dragSlots, bool preferBottom) -> bool
	{
		TNTDragIconWidget* best = nullptr;
		int bestY = preferBottom ? -0x7FFFFFFF : 0x7FFFFFFF;

		for (TLBSWidget* w : dragSlots)
		{
			if (w == nullptr || w->getVTable() != dragVtable || belongsToSubtree(w, widget_))
				continue;

			auto* slot = reinterpret_cast<TNTDragIconWidget*>(w);
			const int16_t slotType = slot->getSlotType();
			if (isNativeItemInfoRejectedSlotType(slotType))
				continue;

			const Border b = slot->getBorder();
			const int y = b.topLeftY;
			if (best == nullptr || (preferBottom ? (y > bestY) : (y < bestY)))
			{
				best = slot;
				bestY = y;
			}
		}

		if (best == nullptr)
			return false;

		rewardNativeInfoSlotType_ = best->getSlotType();
		rewardNativeInfoSlotSubType_ = best->getSlotSubType();
		rewardNativeInfoGridBehavior_ = best->getGridBehavior();
		return true;
	};

	auto inventoryWidgets = widgetParent_->findClasses(std::string("TNTCharacterInventoryInfoWidget"));
	for (TLBSWidget* inventoryRoot : inventoryWidgets)
	{
		if (inventoryRoot == nullptr)
			continue;

		std::vector<TLBSWidget*> dragSlots;
		collectWidgetsByVtableRecursive(inventoryRoot, dragVtable, dragSlots);
		if (adoptFromDragSlots(dragSlots, false))
			break;
	}

	if (isNativeItemInfoRejectedSlotType(rewardNativeInfoSlotType_))
	{
		std::vector<TLBSWidget*> dragSlots;
		collectWidgetsByVtableRecursive(widgetParent_, dragVtable, dragSlots);
		(void)adoptFromDragSlots(dragSlots, false);
	}

	if (isNativeItemInfoRejectedSlotType(rewardNativeInfoSlotType_))
		return false;

	int flatIndex = 0;
	auto applyRoute = [this, &flatIndex](auto& slots)
	{
		for (auto* slot : slots)
		{
			if (slot == nullptr)
			{
				++flatIndex;
				continue;
			}

			slot->setSlotType(rewardNativeInfoSlotType_);
			int16_t slotSubType = rewardNativeInfoSlotSubType_;
			if (usesSubtypeDrivenRewardInfoRoute(rewardNativeInfoSlotType_) && slotSubType <= 0)
				slotSubType = getRewardRouteSubTypeForSlot(flatIndex);
			slot->setSlotSubType(slotSubType);
			slot->setGridBehavior(rewardNativeInfoGridBehavior_);
			slot->setHandlingClick(true);
			slot->setAcceptDrop(false);
			slot->setDragEnabled(false);
			*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(slot) + 0xD2) = 0;
			*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(slot) + 0xD3) = 0;
			++flatIndex;
		}
	};

	applyRoute(rewardIconsTop_);
	applyRoute(rewardIconsMiddleLeft_);
	applyRoute(rewardIconsMiddleRight_);
	return true;
}

bool MissionWidget::syncRewardSlotRoutingFromInventoryMatch(
	TNTDragIconWidget* slot,
	IconProperties* icon,
	int flatIndex) noexcept
{
	if (slot == nullptr || icon == nullptr || widgetParent_ == nullptr)
		return false;

	const uintptr_t targetProto = *reinterpret_cast<const uintptr_t*>(
		reinterpret_cast<const uint8_t*>(icon) + 0x08);
	const int16_t targetImageId = *reinterpret_cast<const int16_t*>(
		reinterpret_cast<const uint8_t*>(icon) + 0x0C);

	auto inventoryWidgets = widgetParent_->findClasses(std::string("TNTCharacterInventoryInfoWidget"));
	if (inventoryWidgets.empty())
		return false;

	static const uint32_t dragVtable = static_cast<uint32_t>(
		ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable());
	if (dragVtable == 0)
		return false;

	std::vector<TLBSWidget*> dragSlots;
	collectWidgetsByVtableRecursive(inventoryWidgets.front(), dragVtable, dragSlots);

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

	TNTDragIconWidget* src = protoMatch != nullptr ? protoMatch : imageMatch;
	if (src == nullptr)
		return false;

	slot->setSlotType(src->getSlotType());
	slot->setSlotSubType(src->getSlotSubType());
	if (usesSubtypeDrivenRewardInfoRoute(slot->getSlotType()) && slot->getSlotSubType() <= 0)
		slot->setSlotSubType(getRewardRouteSubTypeForSlot(flatIndex));
	slot->setSlotIndex(src->getSlotIndex());
	slot->setGridBehavior(src->getGridBehavior());
	slot->setHandlingClick(true);
	slot->setAcceptDrop(false);
	slot->setDragEnabled(false);
	*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(slot) + 0xD2) = 0;
	*reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(slot) + 0xD3) = 0;
	return true;
}

const char* MissionWidget::dragSlotLogTag() const noexcept
{
	return "MissionWidget";
}

TNTDragIconWidget* MissionWidget::getTopDragSlotWidget() const noexcept
{
	return nullptr;
}

void MissionWidget::onTopDragSlotDrop(TNTDragIconWidget* slot, TNTIconWidget* senderWidget, IconProperties* sourceIcon)
{
	(void)slot;
	(void)senderWidget;
	(void)sourceIcon;
}

void MissionWidget::onTopDragSlotClickRelease(TNTDragIconWidget* slot, void* sender) noexcept
{
	(void)slot;
	(void)sender;
}

void MissionWidget::centerInParent()
{
	if (widget_ == nullptr || widgetParent_ == nullptr)
		return;

	const int width = widget_->getWidth() > 0 ? widget_->getWidth() : kWindowWidth;
	const int height = widget_->getHeight() > 0 ? widget_->getHeight() : kWindowHeight;
	const int x = (std::max)(0, (widgetParent_->getWidth() - width) / 2);
	const int y = (std::max)(0, (widgetParent_->getHeight() - height) / 2);
	widget_->setWidgetPosition(static_cast<int16_t>(x), static_cast<int16_t>(y));
}

void MissionWidget::updateEscapeActivation() noexcept
{
	const bool isLeftMouseDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
	const bool leftPressedThisTick = isLeftMouseDown && !wasLeftMouseDown_;
	wasLeftMouseDown_ = isLeftMouseDown;

	if (!leftPressedThisTick)
		return;

	if (!IsVisible() || widget_ == nullptr)
	{
		escapeArmed_ = false;
		return;
	}

	auto isCursorOverRewardSlot = [this]() noexcept -> bool
	{
		auto hitsRow = [this](auto& slots) noexcept -> bool
		{
			for (auto* slot : slots)
			{
				if (slot == nullptr || slot->getIconProperties() == nullptr)
					continue;

				int16_t localX = 0;
				int16_t localY = 0;
				if (tryGetSlotLocalCursorPos(widget_, slot, localX, localY))
					return true;
			}
			return false;
		};

		return
			hitsRow(rewardIconsTop_) ||
			hitsRow(rewardIconsMiddleLeft_) ||
			hitsRow(rewardIconsMiddleRight_);
	};

	if (isCursorInsideMissionWindow() && !hasHigherVisibleSiblingAtCursor())
	{
		escapeArmed_ = true;
		if (!isCursorOverRewardSlot())
			bringToFront();
		return;
	}

	escapeArmed_ = false;
}

void MissionWidget::bringToFront() const
{
	if (widget_ == nullptr || widgetParent_ == nullptr)
		return;

	widgetParent_->removeWidget(widget_);
	widgetParent_->addWidget(widget_);
}

bool MissionWidget::isFrontmostSavedWindow() const noexcept
{
	if (widget_ == nullptr || widgetParent_ == nullptr)
		return false;

	TLBSWidgetList siblings = widgetParent_->getChildren();
	const int widgetIndex = widgetParent_->getChildIndex(widget_);
	if (widgetIndex < 0)
		return false;

	for (uint32_t i = static_cast<uint32_t>(widgetIndex + 1); i < siblings.size(); ++i)
	{
		TLBSWidget* sibling = siblings.getItem(static_cast<int>(i));
		if (sibling != nullptr && sibling->isVisible() && sibling->doesSavePosition())
			return false;
	}

	return true;
}

bool MissionWidget::isOnlyVisibleSavedWindow() const noexcept
{
	if (widget_ == nullptr || widgetParent_ == nullptr)
		return false;

	TLBSWidgetList siblings = widgetParent_->getChildren();
	int visibleSavedWindowCount = 0;

	for (uint32_t i = 0; i < siblings.size(); ++i)
	{
		TLBSWidget* sibling = siblings.getItem(static_cast<int>(i));
		if (sibling == nullptr || !sibling->isVisible() || !sibling->doesSavePosition())
			continue;

		++visibleSavedWindowCount;
		if (visibleSavedWindowCount > 1)
			return false;
	}

	return visibleSavedWindowCount == 1 && widget_->isVisible() && widget_->doesSavePosition();
}

bool MissionWidget::isCursorInsideMissionWindow() const noexcept
{
	if (widget_ == nullptr || !widget_->isVisible())
		return false;

	POINT cursorPos{};
	if (!GetCursorPos(&cursorPos))
		return false;

	HWND gameWnd = getHwnd();
	if (gameWnd == nullptr || !ScreenToClient(gameWnd, &cursorPos))
		return false;

	const Border border = widget_->getBorder();
	return cursorPos.x >= border.topLeftX &&
		cursorPos.x < border.botRightX &&
		cursorPos.y >= border.topLeftY &&
		cursorPos.y < border.botRightY;
}

bool MissionWidget::hasHigherVisibleSiblingAtCursor() const noexcept
{
	if (widget_ == nullptr || widgetParent_ == nullptr)
		return false;

	POINT cursorPos{};
	if (!GetCursorPos(&cursorPos))
		return false;

	HWND gameWnd = getHwnd();
	if (gameWnd == nullptr || !ScreenToClient(gameWnd, &cursorPos))
		return false;

	TLBSWidgetList siblings = widgetParent_->getChildren();
	const int widgetIndex = widgetParent_->getChildIndex(widget_);
	if (widgetIndex < 0)
		return false;

	for (uint32_t i = static_cast<uint32_t>(widgetIndex + 1); i < siblings.size(); ++i)
	{
		TLBSWidget* sibling = siblings.getItem(static_cast<int>(i));
		if (sibling == nullptr || sibling == widget_ || !sibling->isVisible())
			continue;

		const Border border = sibling->getBorder();
		if (cursorPos.x >= border.topLeftX &&
			cursorPos.x < border.botRightX &&
			cursorPos.y >= border.topLeftY &&
			cursorPos.y < border.botRightY)
		{
			return true;
		}
	}

	return false;
}

bool MissionWidget::TryParseCustomPacket(const std::string& packet, PendingMissionUpdate& outUpdate)
{
	const std::string_view packetView(packet);
	size_t cursor = 0;
	std::string_view header;
	std::string_view missionGroupToken;
	std::string_view missionKindToken;
	std::string_view missionStateToken;
	std::string_view minimumLevelToken;
	std::string_view maximumLevelToken;
	std::string_view requiredItemVnumToken;
	std::string_view requiredItemCountToken;
	if (!readField(packetView, cursor, header) ||
		!readField(packetView, cursor, missionGroupToken) ||
		!readField(packetView, cursor, missionKindToken) ||
		!readField(packetView, cursor, missionStateToken) ||
		!readField(packetView, cursor, minimumLevelToken) ||
		!readField(packetView, cursor, maximumLevelToken) ||
		!readField(packetView, cursor, requiredItemVnumToken) ||
		!readField(packetView, cursor, requiredItemCountToken))
	{
		return false;
	}

	if (header != kRbr4Header)
		return false;

	int missionGroup = 0;
	int missionKind = 0;
	int missionState = 0;
	int minimumLevel = 0;
	int maximumLevel = 0;
	int requiredItemVnum = 0;
	int requiredItemCount = 0;
	if (!tryParseInt(missionGroupToken, missionGroup) ||
		!tryParseInt(missionKindToken, missionKind) ||
		!tryParseInt(missionStateToken, missionState) ||
		!tryParseInt(minimumLevelToken, minimumLevel) ||
		!tryParseInt(maximumLevelToken, maximumLevel) ||
		!tryParseInt(requiredItemVnumToken, requiredItemVnum) ||
		!tryParseInt(requiredItemCountToken, requiredItemCount))
	{
		return false;
	}

	size_t rewardCursor = cursor;
	std::array<int, kRewardValueTokenCount> rewardValues{};
	bool hasRewardPayload = true;
	for (size_t i = 0; i < rewardValues.size(); ++i)
	{
		std::string_view rewardToken;
		if (!readField(packetView, rewardCursor, rewardToken) || !tryParseInt(rewardToken, rewardValues[i]))
		{
			hasRewardPayload = false;
			break;
		}
	}

	if (hasRewardPayload)
	{
		cursor = rewardCursor;

		size_t rewardIndex = 0;
		for (size_t i = 0; i < kRewardTopSlotCount; ++i)
		{
			outUpdate.topRewards[i].vnum = rewardValues[rewardIndex++];
			outUpdate.topRewards[i].count = rewardValues[rewardIndex++];
		}
		for (size_t i = 0; i < kRewardSpecialSlotCount; ++i)
		{
			outUpdate.specialRewards[i].vnum = rewardValues[rewardIndex++];
			outUpdate.specialRewards[i].count = rewardValues[rewardIndex++];
		}
		for (size_t i = 0; i < kRewardBonusSlotCount; ++i)
		{
			outUpdate.bonusRewards[i].vnum = rewardValues[rewardIndex++];
			outUpdate.bonusRewards[i].count = rewardValues[rewardIndex++];
		}
	}

	while (cursor < packetView.size() && packetView[cursor] == ' ')
		++cursor;

	outUpdate.missionGroup = missionGroup;
	outUpdate.missionKind = missionKind;
	outUpdate.missionState = missionState;
	outUpdate.minimumLevel = minimumLevel;
	outUpdate.maximumLevel = maximumLevel;
	outUpdate.requiredItemVnum = requiredItemVnum;
	outUpdate.requiredItemCount = requiredItemCount;
	splitMissionText(
		normalizeMissionText(packetView.substr(cursor)),
		outUpdate.titleUtf8,
		outUpdate.bodyUtf8,
		outUpdate.footerUtf8);
	return true;
}
