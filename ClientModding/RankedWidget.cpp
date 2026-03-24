#include "RankedWidget.h"

#include "Api/DelphiClasses/ClassSearcher.h"
#include "Api/DelphiClasses/Helpers/ScrollBar.h"
#include "Api/DelphiClasses/TEWCaptionBar.h"
#include "Api/DelphiClasses/TEWControlWidgetEX.h"
#include "Api/DelphiClasses/TEWCustomFormWidget.h"
#include "Api/DelphiClasses/TEWCustomPanelWidget.h"
#include "Api/DelphiClasses/TEWGraphicButtonWidget.h"
#include "Api/DelphiClasses/TEWLabel.h"
#include "Api/DelphiClasses/TLBSWidget.h"
#include "Api/DelphiClasses/TNTCoverIcon.h"
#include "Api/DelphiClasses/TNTDragIconWidget.h"
#include "Api/DelphiClasses/TNTIconWidget.h"
#include "Utils/Logger.h"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <cwchar>
#include <string_view>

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

	struct RankedClassGlyph
	{
		int32_t imageName;
		PictureView view;
	};

	constexpr std::string_view kArkRkdHeader = "ark_rkd";
	constexpr int32_t kPanelImageName = 0x5F000035;
	constexpr int32_t kWindowImageName = 0x5F000039;
	constexpr int32_t kTextureSize = 512;
	constexpr int16_t kWindowWidth = 520;
	constexpr int16_t kWindowHeight = 380;
	constexpr int16_t kTablePanelWidth = 488;
	constexpr int16_t kTablePanelHeight = 290;
	constexpr int16_t kRowPanelWidth = 448;
	constexpr int16_t kRowPanelHeight = 24;
	constexpr int16_t kRowPanelGap = 2;
	constexpr int16_t kScrollBarWidth = 17;
	constexpr int16_t kRowContentOffsetX = -8;
	constexpr int16_t kRankX = 8;
	constexpr int16_t kRankWidth = 28;
	constexpr int16_t kIconX = 38;
	constexpr int16_t kIconSize = 22;
	constexpr int16_t kNameX = 66;
	constexpr int16_t kNameWidth = 128;
	constexpr int16_t kLevelX = 198;
	constexpr int16_t kLevelWidth = 74;
	constexpr int16_t kClassX = 276;
	constexpr int16_t kClassWidth = 72;
	constexpr int16_t kClassIconSize = 18;
	constexpr int16_t kRatingX = 352;
	constexpr int16_t kRatingWidth = 48;
	constexpr int16_t kRecordX = 404;
	constexpr int16_t kRecordWidth = 36;

	const PanelSkin kWindowSkin{ PictureView(1, 1, 112, 121), Margins{ 58, 58, 14, 48 } };

	const std::array<PictureView, 3> kCloseButtonViews{
		PictureView(279, 1, 20, 21),
		PictureView(301, 1, 20, 21),
		PictureView(323, 1, 20, 21),
	};

	RankedWidget* gRankedWidgetInstance = nullptr;

	void __fastcall onRankedWidgetCloseClicked()
	{
		if (gRankedWidgetInstance != nullptr)
			gRankedWidgetInstance->Hide();
	}

	int borderWidth(const Border& border) noexcept
	{
		return border.botRightX - border.topLeftX;
	}

	int borderHeight(const Border& border) noexcept
	{
		return border.botRightY - border.topLeftY;
	}

	Bgra makeBgraRgb(uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha = 0xFF) noexcept
	{
		return Bgra(blue, green, red, alpha);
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

	ImageData makePanelImageData(const PanelSkin& skin, int32_t imageName = kPanelImageName)
	{
		return ImageData(imageName, kTextureSize, kTextureSize, new PictureDisplayer(buildNineSliceViews(skin.source, skin.margins)));
	}

	ImageData makeSingleViewImageData(int32_t imageName, const PictureView& view)
	{
		return ImageData(imageName, kTextureSize, kTextureSize, new PictureDisplayer({ view }));
	}

	void suppressPanelBackground(TEWCustomPanelWidget* panel) noexcept
	{
		if (panel == nullptr)
			return;

		panel->setWidgetBgra(makeBgraRgb(255, 255, 255, 255));
		panel->setPanelFillColor(makeBgraRgb(0, 0, 0, 0));
		panel->setPanelBorderColor(makeBgraRgb(0, 0, 0, 0));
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

	std::string_view trimAsciiView(std::string_view value)
	{
		while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front())))
			value.remove_prefix(1);
		while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())))
			value.remove_suffix(1);
		return value;
	}

	std::string toAsciiLower(std::string_view value)
	{
		std::string lowered;
		lowered.reserve(value.size());
		for (const unsigned char ch : value)
			lowered.push_back(static_cast<char>(std::tolower(ch)));
		return lowered;
	}

	bool tryParseInt(std::string_view token, int& outValue)
	{
		token = trimAsciiView(token);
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

	std::wstring formatRemainingTimeText(int remainingSeconds)
	{
		remainingSeconds = (std::max)(0, remainingSeconds);

		const int days = remainingSeconds / 86400;
		remainingSeconds %= 86400;
		const int hours = remainingSeconds / 3600;
		remainingSeconds %= 3600;
		const int minutes = remainingSeconds / 60;
		const int seconds = remainingSeconds % 60;

		std::wstring text = L"Time remaining: ";
		if (days > 0)
		{
			text.append(std::to_wstring(days));
			text.append(L"d ");
			text.append(std::to_wstring(hours));
			text.append(L"h ");
			text.append(std::to_wstring(minutes));
			text.append(L"min");
			return text;
		}

		if (hours > 0)
		{
			text.append(std::to_wstring(hours));
			text.append(L"h ");
			text.append(std::to_wstring(minutes));
			text.append(L"min");
			return text;
		}

		if (minutes > 0)
		{
			text.append(std::to_wstring(minutes));
			text.append(L"min ");
			text.append(std::to_wstring(seconds));
			text.append(L"s");
			return text;
		}

		text.append(std::to_wstring(seconds));
		text.append(L"s");
		return text;
	}

	bool tryParseClassId(std::string_view token, int& outValue)
	{
		if (tryParseInt(token, outValue))
			return true;

		const std::string lowered = toAsciiLower(trimAsciiView(token));
		if (lowered == "adventurer")
		{
			outValue = 0;
			return true;
		}
		if (lowered == "swordman" || lowered == "swordsman")
		{
			outValue = 1;
			return true;
		}
		if (lowered == "archer")
		{
			outValue = 2;
			return true;
		}
		if (lowered == "magician" || lowered == "mage")
		{
			outValue = 3;
			return true;
		}
		if (lowered == "wrestler" || lowered == "martialartist" || lowered == "martial_artist")
		{
			outValue = 4;
			return true;
		}
		if (lowered == "unknown")
		{
			outValue = 5;
			return true;
		}

		return false;
	}

	const RankedClassGlyph* getRankedClassGlyph(int classId) noexcept
	{
		// Ghidra: the family-management job renderer switches on the native job kind
		// and assigns TEW image data directly through FUN_004a4d44. The five job glyphs
		// come from NStpu atlases, not NSip icon ids:
		//   0x5F000030 + tables 0x78bb78 / 0x78e640 / 0x78e838 / 0x78d3a0
		//   0x5F000108 + table 0x78c454
		// For the ranked widget we mirror the visible first-state slices.
		static const RankedClassGlyph kGlyphs[]{
			{ 1593835568, PictureView(200, 241, 18, 18) }, // adventurer
			{ 1593835568, PictureView(164, 223, 18, 18) }, // swordsman
			{ 1593835568, PictureView(146, 241, 18, 18) }, // archer
			{ 1593835568, PictureView(146, 223, 18, 18) }, // magician
			{ 1593835784, PictureView(385, 0, 18, 18) },   // martial artist
		};

		if (classId < 0 || classId >= static_cast<int>(std::size(kGlyphs)))
			return nullptr;
		return &kGlyphs[classId];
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

	std::vector<std::string> splitByChar(std::string_view text, char delimiter)
	{
		std::vector<std::string> values;
		size_t start = 0;
		while (start <= text.size())
		{
			const size_t end = text.find(delimiter, start);
			const std::string_view piece = end == std::string_view::npos
				? text.substr(start)
				: text.substr(start, end - start);
			values.emplace_back(trimAsciiView(piece));
			if (end == std::string_view::npos)
				break;
			start = end + 1;
		}
		return values;
	}

	std::vector<std::string> splitWhitespace(std::string_view text)
	{
		std::vector<std::string> values;
		size_t cursor = 0;
		while (cursor < text.size())
		{
			while (cursor < text.size() && std::isspace(static_cast<unsigned char>(text[cursor])))
				++cursor;
			if (cursor >= text.size())
				break;

			size_t end = cursor;
			while (end < text.size() && !std::isspace(static_cast<unsigned char>(text[end])))
				++end;

			values.emplace_back(text.substr(cursor, end - cursor));
			cursor = end;
		}
		return values;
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

		const uint32_t dragVtable = static_cast<uint32_t>(
			ClassSearcher::GetClassInfoFromName("TNTDragIconWidget").GetVTable());
		const uint32_t coverVtable = static_cast<uint32_t>(
			ClassSearcher::GetClassInfoFromName("TNTCoverIcon").GetVTable());
		const uint32_t iconVtable = static_cast<uint32_t>(
			ClassSearcher::GetClassInfoFromName("TNTIconWidget").GetVTable());

		std::vector<TLBSWidget*> dragMatches;
		std::vector<TLBSWidget*> coverMatches;
		std::vector<TLBSWidget*> iconMatches;
		collectWidgetsByVtableRecursive(searchRoot, dragVtable, dragMatches);
		collectWidgetsByVtableRecursive(searchRoot, coverVtable, coverMatches);
		collectWidgetsByVtableRecursive(searchRoot, iconVtable, iconMatches);

		auto pickFirstUsable = [ownedRoot](const std::vector<TLBSWidget*>& matches) -> TNTIconWidget*
		{
			for (TLBSWidget* match : matches)
			{
				if (match == nullptr || belongsToSubtree(match, ownedRoot))
					continue;

				auto* source = reinterpret_cast<TNTIconWidget*>(match);
				if (source->getImageData() == ImageData())
					continue;

				return source;
			}
			return nullptr;
		};

		TNTIconWidget* templateIcon = pickFirstUsable(dragMatches);
		if (templateIcon == nullptr)
			templateIcon = pickFirstUsable(coverMatches);
		if (templateIcon == nullptr)
			templateIcon = pickFirstUsable(iconMatches);
		if (templateIcon == nullptr)
			return false;

		copyIconVisualStyle(target, templateIcon);
		target->setWidgetBgra(makeBgraRgb(255, 255, 255));
		target->setResized(true);
		target->setHandlingClick(false);
		target->setVisible(true);
		return true;
	}
}

bool RankedWidget::Initialize(TLBSWidget* parent)
{
	if (parent == nullptr)
		return false;

	requestedParent_ = parent;
	widgetParent_ = parent;
	gRankedWidgetInstance = this;
	return ensureWidget();
}

void RankedWidget::EnqueueCustomPacket(const std::string& packet)
{
	PendingUpdate update;
	if (!TryParseCustomPacket(packet, update))
	{
		Logger::Error("Failed parsing ark_rkd packet: %s", packet.c_str());
		return;
	}

	std::lock_guard<std::mutex> lock(pendingMutex_);
	pendingUpdates_.push_back(std::move(update));
}

void RankedWidget::Tick()
{
	if (!ensureWidget())
		return;

	std::vector<PendingUpdate> updates;
	{
		std::lock_guard<std::mutex> lock(pendingMutex_);
		if (!pendingUpdates_.empty())
			updates.swap(pendingUpdates_);
	}

	for (const PendingUpdate& update : updates)
		applyUpdate(update);

	if (hasRemainingTime_)
	{
		const int remainingSeconds = getCurrentRemainingSeconds();
		if (remainingSeconds != lastRenderedRemainingSeconds_)
			updateSummary();
	}
}

void RankedWidget::Hide()
{
	if (widget_ != nullptr)
		widget_->setVisible(false);
}

bool RankedWidget::IsVisible() const noexcept
{
	return widget_ != nullptr && widget_->isVisible();
}

bool RankedWidget::ensureWidget()
{
	if (widget_ != nullptr)
		return true;
	if (requestedParent_ == nullptr)
		return false;

	widgetParent_ = requestedParent_;
	return createWidgetTree();
}

bool RankedWidget::createWidgetTree()
{
	if (widgetParent_ == nullptr)
		return false;

	widget_ = new TEWCustomFormWidget(
		widgetParent_,
		Border(0, 0, kWindowWidth, kWindowHeight),
		makePanelImageData(kWindowSkin, kWindowImageName),
		buildNineSlicePadding(Border(0, 0, kWindowWidth, kWindowHeight), kWindowSkin.margins));
	if (widget_ == nullptr)
		return false;

	widget_->setMovable(true);
	widget_->setLockPositionToScreen(true);
	widget_->setLockMargin(1);
	widget_->setHandlingClick(true);
	widget_->shouldSavePosition(true);
	widgetParent_->addWidget(widget_);

	captionBar_ = new TEWCaptionBar(
		widget_,
		Border(2, 2, static_cast<int16_t>(kWindowWidth - 4), 33),
		Bgra(0, 0, 0, 0),
		TextStyle(2),
		TextPosition(8, 7, static_cast<int16_t>(kWindowWidth - 31), 21, new WString(L"Ranked Table"), true));
	widget_->addWidget(captionBar_);
	captionBar_->setWidgetBgra(Bgra(0, 0, 0, 0));
	captionBar_->setVisible(true);

	closeButton_ = new TEWGraphicButtonWidget(
		widget_,
		Border(static_cast<int16_t>(kWindowWidth - 25), 7, 20, 21),
		Bgra(255, 255, 255, 255),
		ImageData(kWindowImageName, kTextureSize, kTextureSize, new PictureDisplayer({
			kCloseButtonViews[0],
			kCloseButtonViews[1],
			kCloseButtonViews[2],
		})),
		ImagePadding(),
		Callback(onRankedWidgetCloseClicked, 0),
		2,
		3);
	widget_->addWidget(closeButton_);
	closeButton_->setVisible(true);

	tablePanel_ = new TEWCustomPanelWidget(
		widget_,
		Border(16, 42, kTablePanelWidth, kTablePanelHeight),
		ImageData(),
		ImagePadding());
	widget_->addWidget(tablePanel_);
	tablePanel_->setWidgetBgra(makeBgraRgb(255, 255, 255, 255));
	tablePanel_->setPanelFillColor(makeBgraRgb(36, 43, 47, 228));
	tablePanel_->setPanelBorderColor(makeBgraRgb(108, 116, 122, 228));
	tablePanel_->setHandlingClick(false);
	tablePanel_->setVisible(true);

	headerPanel_ = new TEWCustomPanelWidget(
		tablePanel_,
		Border(0, 0, kTablePanelWidth, 26),
		ImageData(),
		ImagePadding());
	tablePanel_->addWidget(headerPanel_);
	suppressPanelBackground(headerPanel_);
	headerPanel_->setHandlingClick(false);
	headerPanel_->setVisible(true);

	auto createHeaderLabel = [this](int16_t x, int16_t width, const wchar_t* text, TextAlignment alignment)
	{
		const int16_t leftInset = alignment == TextAlignment::CenteredLeft ? 0 : 6;
		const int16_t textWidth = static_cast<int16_t>((std::max)(0, width - (leftInset * 2)));
		auto* label = new TEWLabel(
			headerPanel_,
			Border(static_cast<int16_t>(x + leftInset), 5, textWidth, 14),
			TextStyle(1, TextShadowOrientation::ShadowBottomRight, makeBgraRgb(245, 245, 245), makeBgraRgb(18, 18, 18), alignment),
			TextPosition(0, 0, textWidth, 13, new WString(text), true));
		headerPanel_->addWidget(label);
		label->setVisible(true);
		return label;
	};

	auto* headerDivider = new TEWCustomPanelWidget(
		tablePanel_,
		Border(8, 25, 472, 1),
		ImageData(),
		ImagePadding());
	tablePanel_->addWidget(headerDivider);
	headerDivider->setHandlingClick(false);
	headerDivider->setWidgetBgra(makeBgraRgb(120, 120, 120, 200));
	headerDivider->setPanelFillColor(makeBgraRgb(110, 110, 110, 200));
	headerDivider->setPanelBorderColor(makeBgraRgb(110, 110, 110, 200));
	headerDivider->setVisible(true);

	(void)createHeaderLabel(kRankX, kRankWidth, L"#", TextAlignment::CenteredCentered);
	(void)createHeaderLabel(kNameX, kNameWidth, L"Name", TextAlignment::CenteredLeft);
	(void)createHeaderLabel(kLevelX, kLevelWidth, L"Level", TextAlignment::CenteredCentered);
	(void)createHeaderLabel(kClassX, kClassWidth, L"Job", TextAlignment::CenteredCentered);
	(void)createHeaderLabel(kRatingX, kRatingWidth, L"Rate", TextAlignment::CenteredCentered);
	(void)createHeaderLabel(kRecordX, kRecordWidth, L"W/L", TextAlignment::CenteredCentered);

	scrollBar_ = new ScrollBar(
		tablePanel_,
		Border(464, 24, kScrollBarWidth, 258),
		[this](int16_t index) { onScrollChanged(index); },
		static_cast<int16_t>(kVisibleRowCount));
	scrollBar_->SetCurrentItemsNumber(0);
	scrollBar_->SetCurrentIndex(0);

	auto createRowLabel = [](TLBSWidget* parent, int16_t x, int16_t width, TextAlignment alignment)
	{
		auto* label = new TEWLabel(
			parent,
			Border(x, 3, width, 18),
			TextStyle(1, TextShadowOrientation::ShadowBottomRight, makeBgraRgb(248, 248, 248), makeBgraRgb(16, 16, 16), alignment),
			TextPosition(0, 0, width, 16, new WString(L""), true));
		parent->addWidget(label);
		label->setVisible(false);
		return label;
	};

	for (int i = 0; i < kVisibleRowCount; ++i)
	{
		RowWidgets& row = rows_[i];
		row.panel = new TEWCustomPanelWidget(
			tablePanel_,
			Border(8, static_cast<int16_t>(31 + i * (kRowPanelHeight + kRowPanelGap)), kRowPanelWidth, kRowPanelHeight),
			ImageData(),
			ImagePadding());
		tablePanel_->addWidget(row.panel);
		suppressPanelBackground(row.panel);
		row.panel->setHandlingClick(false);
		row.panel->setVisible(false);

		row.rankLabel = createRowLabel(row.panel, static_cast<int16_t>(kRankX + kRowContentOffsetX), kRankWidth, TextAlignment::CenteredCentered);
		row.icon = new TNTIconWidget(row.panel, Border(static_cast<int16_t>(kIconX + kRowContentOffsetX), 1, kIconSize, kIconSize), 1, 0);
		row.panel->addWidget(row.icon);
		row.icon->setIconProperties(nullptr);
		row.icon->setHandlingClick(false);
		row.icon->setVisible(false);
		row.iconProperties = new IconProperties();
		std::memset(row.iconProperties, 0, sizeof(IconProperties));
		row.nameLabel = createRowLabel(row.panel, static_cast<int16_t>(kNameX + kRowContentOffsetX), kNameWidth, TextAlignment::CenteredLeft);
		row.levelLabel = createRowLabel(row.panel, static_cast<int16_t>(kLevelX + kRowContentOffsetX), kLevelWidth, TextAlignment::CenteredCentered);
		row.classIcon = new TEWControlWidgetEX(
			row.panel,
			Border(
				static_cast<int16_t>(kClassX + kRowContentOffsetX + ((kClassWidth - kClassIconSize) / 2)),
				3,
				kClassIconSize,
				kClassIconSize),
			makeBgraRgb(255, 255, 255),
			ImageData());
		row.panel->addWidget(row.classIcon);
		row.classIcon->setHandlingClick(false);
		row.classIcon->setVisible(false);
		row.ratingLabel = createRowLabel(row.panel, static_cast<int16_t>(kRatingX + kRowContentOffsetX), kRatingWidth, TextAlignment::CenteredCentered);
		row.recordLabel = createRowLabel(row.panel, static_cast<int16_t>(kRecordX + kRowContentOffsetX), kRecordWidth, TextAlignment::CenteredCentered);
	}

	summaryLabel_ = new TEWLabel(
		widget_,
		Border(18, 344, 250, 16),
		TextStyle(1, TextShadowOrientation::ShadowBottomRight, makeBgraRgb(255, 246, 226), makeBgraRgb(42, 26, 10), TextAlignment::CenteredLeft),
		TextPosition(0, 0, 248, 14, new WString(L"Time remaining: --"), true));
	widget_->addWidget(summaryLabel_);
	summaryLabel_->setVisible(true);

	emptyStateLabel_ = new TEWLabel(
		tablePanel_,
		Border(24, 132, 420, 18),
		TextStyle(2, TextShadowOrientation::ShadowBottomRight, makeBgraRgb(244, 229, 188), makeBgraRgb(60, 40, 20), TextAlignment::CenteredCentered),
		TextPosition(0, 0, 418, 16, new WString(L"No ranked entries received."), true));
	tablePanel_->addWidget(emptyStateLabel_);
	emptyStateLabel_->setVisible(true);

	updateSummary();
	centerInParent();
	widget_->setVisible(false);
	return true;
}

void RankedWidget::applyUpdate(const PendingUpdate& update)
{
	entries_ = update.entries;
	hasRemainingTime_ = update.remainingSeconds >= 0;
	remainingTimeDeadlineMs_ = hasRemainingTime_
		? GetTickCount64() + (static_cast<uint64_t>(update.remainingSeconds) * 1000ULL)
		: 0;
	lastRenderedRemainingSeconds_ = -1;
	scrollIndex_ = 0;

	if (scrollBar_ != nullptr)
	{
		scrollBar_->SetCurrentItemsNumber(static_cast<int16_t>(entries_.size()));
		scrollBar_->SetCurrentIndex(0);
	}

	updateSummary();
	applyVisibleRows();
	if (!widget_->isVisible())
		centerInParent();
	bringToFront();
	widget_->setVisible(true);
}

void RankedWidget::applyVisibleRows()
{
	bootstrapRowIconVisualStyle();

	const size_t startIndex = static_cast<size_t>((std::max)(0, static_cast<int>(scrollIndex_)));
	bool hasVisibleRow = false;

	for (size_t i = 0; i < rows_.size(); ++i)
	{
		RowWidgets& row = rows_[i];
		const size_t entryIndex = startIndex + i;
		if (entryIndex >= entries_.size())
		{
			clearRow(row);
			continue;
		}

		const RankedEntry& entry = entries_[entryIndex];
		setRowVisible(row, true);
		hasVisibleRow = true;

		row.rankLabel->setText(storeDelphiWideText(row.textStorage[0], std::to_wstring(entryIndex + 1)));
		row.nameLabel->setText(storeDelphiWideText(row.textStorage[1], widenBestEffort(entry.playerName)));
		row.levelLabel->setText(storeDelphiWideText(row.textStorage[2], widenBestEffort(entry.level)));
		row.ratingLabel->setText(storeDelphiWideText(row.textStorage[3], widenBestEffort(entry.rating)));
		row.recordLabel->setText(storeDelphiWideText(
			row.textStorage[4],
			widenBestEffort(entry.wins + "/" + entry.losses)));
		setRowIcon(row, entry.iconId);
		setRowClassIcon(row, entry.playerClassId);
	}

	if (emptyStateLabel_ != nullptr)
		emptyStateLabel_->setVisible(!hasVisibleRow);
}

void RankedWidget::updateSummary()
{
	if (summaryLabel_ == nullptr)
		return;

	const int remainingSeconds = getCurrentRemainingSeconds();
	summaryLabel_->setText(storeDelphiWideText(
		summaryTextStorage_,
		hasRemainingTime_ ? formatRemainingTimeText(remainingSeconds) : std::wstring(L"Time remaining: --")));
	summaryLabel_->setVisible(true);
	lastRenderedRemainingSeconds_ = hasRemainingTime_ ? remainingSeconds : -1;
}

void RankedWidget::setRowVisible(RowWidgets& row, bool visible)
{
	if (row.panel != nullptr)
		row.panel->setVisible(visible);
	if (row.rankLabel != nullptr)
		row.rankLabel->setVisible(visible);
	if (row.icon != nullptr)
		row.icon->setVisible(visible && row.icon->getIconProperties() != nullptr);
	if (row.nameLabel != nullptr)
		row.nameLabel->setVisible(visible);
	if (row.levelLabel != nullptr)
		row.levelLabel->setVisible(visible);
	if (row.classIcon != nullptr)
		row.classIcon->setVisible(visible && row.classIcon->getImageData() != ImageData());
	if (row.ratingLabel != nullptr)
		row.ratingLabel->setVisible(visible);
	if (row.recordLabel != nullptr)
		row.recordLabel->setVisible(visible);
}

void RankedWidget::clearRow(RowWidgets& row)
{
	if (row.rankLabel != nullptr)
		row.rankLabel->setText(storeDelphiWideText(row.textStorage[0], L""));
	if (row.nameLabel != nullptr)
		row.nameLabel->setText(storeDelphiWideText(row.textStorage[1], L""));
	if (row.levelLabel != nullptr)
		row.levelLabel->setText(storeDelphiWideText(row.textStorage[2], L""));
	if (row.ratingLabel != nullptr)
		row.ratingLabel->setText(storeDelphiWideText(row.textStorage[3], L""));
	if (row.recordLabel != nullptr)
		row.recordLabel->setText(storeDelphiWideText(row.textStorage[4], L""));
	if (row.icon != nullptr)
	{
		row.icon->setIconProperties(nullptr);
		row.icon->setVisible(false);
	}
	if (row.classIcon != nullptr)
	{
		row.classIcon->setImageData(ImageData());
		row.classIcon->setVisible(false);
	}
	setRowVisible(row, false);
}

void RankedWidget::setRowIcon(RowWidgets& row, int iconId)
{
	if (row.icon == nullptr || row.iconProperties == nullptr)
		return;

	if (iconId <= 0)
	{
		row.icon->setIconProperties(nullptr);
		row.icon->setVisible(false);
		return;
	}

	std::memset(row.iconProperties, 0, sizeof(IconProperties));
	row.iconProperties->setImageId(static_cast<int16_t>((std::min)(iconId, 0x7FFF)));
	row.icon->setIconProperties(row.iconProperties);
	row.icon->setWidgetBgra(makeBgraRgb(255, 255, 255));
	row.icon->setResized(true);
	row.icon->setHandlingClick(false);
	row.icon->setVisible(true);
}

void RankedWidget::setRowClassIcon(RowWidgets& row, int classId)
{
	if (row.classIcon == nullptr)
		return;

	const RankedClassGlyph* glyph = getRankedClassGlyph(classId);
	if (glyph == nullptr)
	{
		row.classIcon->setImageData(ImageData());
		row.classIcon->setVisible(false);
		return;
	}

	row.classIcon->setImageData(makeSingleViewImageData(glyph->imageName, glyph->view));
	row.classIcon->setWidgetBgra(makeBgraRgb(255, 255, 255));
	row.classIcon->setHandlingClick(false);
	row.classIcon->setVisible(true);
}

void RankedWidget::bootstrapRowIconVisualStyle() noexcept
{
	if (iconVisualStyleCopied_ || widgetParent_ == nullptr || widget_ == nullptr)
		return;

	TNTIconWidget* templateTarget = nullptr;
	for (RowWidgets& row : rows_)
	{
		if (row.icon != nullptr)
		{
			templateTarget = row.icon;
			break;
		}
	}

	if (templateTarget == nullptr)
		return;

	if (!bootstrapIconVisualStyleFromLiveTree(widgetParent_, widget_, templateTarget))
		return;

	auto applyTemplateStyle = [templateTarget](TNTIconWidget* widget)
	{
		if (widget == nullptr || widget == templateTarget)
			return;
		copyIconVisualStyle(widget, templateTarget);
		widget->setWidgetBgra(makeBgraRgb(255, 255, 255));
		widget->setResized(true);
		widget->setHandlingClick(false);
		widget->setVisible(false);
	};

	for (RowWidgets& row : rows_)
	{
		applyTemplateStyle(row.icon);
	}

	iconVisualStyleCopied_ = true;
}

void RankedWidget::onScrollChanged(int16_t index) noexcept
{
	scrollIndex_ = (std::max)(static_cast<int16_t>(0), index);
	applyVisibleRows();
}

void RankedWidget::centerInParent()
{
	if (widget_ == nullptr || widgetParent_ == nullptr)
		return;

	const int x = (std::max)(0, (widgetParent_->getWidth() - widget_->getWidth()) / 2);
	const int y = (std::max)(0, (widgetParent_->getHeight() - widget_->getHeight()) / 2);
	widget_->setWidgetPosition(static_cast<int16_t>(x), static_cast<int16_t>(y));
}

void RankedWidget::bringToFront() const
{
	if (widget_ == nullptr || widgetParent_ == nullptr)
		return;

	widgetParent_->removeWidget(widget_);
	widgetParent_->addWidget(widget_);
}

int RankedWidget::getCurrentRemainingSeconds() const noexcept
{
	if (!hasRemainingTime_)
		return -1;

	const uint64_t nowMs = GetTickCount64();
	if (nowMs >= remainingTimeDeadlineMs_)
		return 0;

	const uint64_t remainingMs = remainingTimeDeadlineMs_ - nowMs;
	return static_cast<int>((remainingMs + 999ULL) / 1000ULL);
}

bool RankedWidget::TryParseCustomPacket(const std::string& packet, PendingUpdate& outUpdate)
{
	outUpdate.remainingSeconds = -1;
	outUpdate.entries.clear();

	const std::string_view packetView(packet);
	size_t cursor = 0;
	std::string_view header;
	if (!readField(packetView, cursor, header) || header != kArkRkdHeader)
		return false;

	while (cursor < packetView.size() && packetView[cursor] == ' ')
		++cursor;

	std::string_view payload = packetView.substr(cursor);
	payload = trimAsciiView(payload);
	if (payload.empty())
		return true;

	const auto parseRows = [](std::string_view payloadText, std::vector<RankedEntry>& outEntries) -> bool
	{
		outEntries.clear();

		size_t rowStart = 0;
		while (rowStart <= payloadText.size())
		{
			const size_t rowEnd = payloadText.find('|', rowStart);
			const std::string_view rowText = rowEnd == std::string_view::npos
				? payloadText.substr(rowStart)
				: payloadText.substr(rowStart, rowEnd - rowStart);

			RankedEntry entry;
			const std::string_view trimmedRow = trimAsciiView(rowText);
			if (!trimmedRow.empty())
			{
				if (!tryParseRow(trimmedRow, entry))
					return false;
				outEntries.push_back(std::move(entry));
			}

			if (rowEnd == std::string_view::npos)
				break;
			rowStart = rowEnd + 1;
		}

		return true;
	};

	size_t timerCursor = cursor;
	std::string_view timerField;
	if (readField(packetView, timerCursor, timerField))
	{
		int remainingSeconds = 0;
		if (tryParseInt(timerField, remainingSeconds))
		{
			std::vector<RankedEntry> timedEntries;
			std::string_view timedPayload = trimAsciiView(packetView.substr(timerCursor));
			if (timedPayload.empty() || parseRows(timedPayload, timedEntries))
			{
				outUpdate.remainingSeconds = (std::max)(0, remainingSeconds);
				outUpdate.entries = std::move(timedEntries);
				return true;
			}
		}
	}

	return parseRows(payload, outUpdate.entries);
}

bool RankedWidget::tryParseRow(std::string_view rowText, RankedEntry& outEntry)
{
	rowText = trimAsciiView(rowText);
	if (rowText.empty())
		return false;

	char delimiter = '\0';
	for (char candidate : { '^', ';', '.' })
	{
		if (rowText.find(candidate) != std::string_view::npos)
		{
			delimiter = candidate;
			break;
		}
	}

	std::vector<std::string> fields = delimiter != '\0'
		? splitByChar(rowText, delimiter)
		: splitWhitespace(rowText);

	if (delimiter == '\0' && fields.size() > 7)
	{
		std::vector<std::string> collapsed;
		collapsed.reserve(7);
		collapsed.push_back(fields.front());

		std::string playerName;
		for (size_t i = 1; i + 5 < fields.size(); ++i)
		{
			if (!playerName.empty())
				playerName.push_back(' ');
			playerName.append(fields[i]);
		}
		collapsed.push_back(std::move(playerName));
		collapsed.insert(collapsed.end(), fields.end() - 5, fields.end());
		fields = std::move(collapsed);
	}

	if (fields.size() == 6)
	{
		std::vector<std::string> recordParts = splitByChar(fields.back(), ',');
		if (recordParts.size() == 2)
		{
			fields.back() = std::move(recordParts[0]);
			fields.push_back(std::move(recordParts[1]));
		}
	}

	if (fields.size() != 7)
		return false;

	int iconId = 0;
	if (!tryParseInt(fields[0], iconId))
		return false;

	outEntry.iconId = (std::max)(0, iconId);
	outEntry.playerName = std::move(fields[1]);
	outEntry.level = std::move(fields[2]);
	int classId = 0;
	if (!tryParseClassId(fields[3], classId))
		return false;

	outEntry.playerClassId = classId;
	outEntry.rating = std::move(fields[4]);
	outEntry.wins = std::move(fields[5]);
	outEntry.losses = std::move(fields[6]);
	return !outEntry.playerName.empty();
}
