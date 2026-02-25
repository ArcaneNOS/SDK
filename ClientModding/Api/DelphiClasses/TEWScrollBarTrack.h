#pragma once
#include "TEWCustomPanelWidget.h"
#include "TEWScrollBarThumb.h"
#include "../Properties/Logical/Callback.h"
#pragma pack(push, 1)

class TEWScrollBarTrack : public TEWCustomPanelWidget
{
public:
	TEWScrollBarTrack()
		: TEWCustomPanelWidget(nullptr, Border(), ImageData(), ImagePadding(), ClassSearcher::GetClassInfoFromName("TEWScrollBarTrack").GetVTable())
	{
		currentIndex = 0;
		isWorking = true;
		isHandlingClick = true;
	}

	TEWScrollBarTrack(TLBSWidget* Parent, Border Border, ImageData PanelImage, ImagePadding ImagePadding, Callback Callback, TEWScrollBarThumb* ScrollThumb)
		: TEWCustomPanelWidget(Parent, Border, PanelImage, ImagePadding, ClassSearcher::GetClassInfoFromName("TEWScrollBarTrack").GetVTable())
		, scrollThumb(ScrollThumb)
		, callback(Callback)
	{
		addWidget(ScrollThumb);
		currentIndex = 0;
		isWorking = false;
		isHandlingClick = true;
		widgetBgra = Bgra(255, 255, 255, 255);
	}

	[[nodiscard]] Callback getCallback() const { return callback; }
	void setCallback(Callback Callback) { callback = Callback; }

	void setScrollBarThumb(TEWScrollBarThumb* ScrollThumb) { scrollThumb = ScrollThumb; }

	void setCurrentMaxIndex(int16_t CurrentMaxIndex) noexcept { currentMaxIndex = CurrentMaxIndex; }
	void setCurrentIndex(int16_t CurrentIndex) noexcept { currentIndex = CurrentIndex; }
	void setScrollStep(float ScrollStep) noexcept { scrollStep = ScrollStep; }

	[[nodiscard]] int16_t getCurrentIndex() const noexcept { return currentIndex; }
	[[nodiscard]] int16_t getCurrentMaxIndex() const noexcept { return currentMaxIndex; }
	[[nodiscard]] TEWScrollBarThumb* getScrollThumb() noexcept { return scrollThumb; }

protected:
	char unknown19[4];				// 0xAC
	TEWScrollBarThumb* scrollThumb;	// 0xB0
	int16_t currentIndex;			// 0xB4
	int16_t currentMaxIndex;		// 0xB6
	bool isWorking;					// 0xB8 If you turn this to 0 and move the bar the index will be 0 (this is normally set to 1) -- seems to be 0=vertical/1=horizontal?
	char unknown20;					// 0xB9
	int16_t unknown21;				// 0xBA Seems unused, could not find any read/write from/to it but there's not 0 for History panel
	int32_t unknown22;				// 0xBC Same
	float scrollStep;				// 0xC0
	int32_t unknown23;				// 0xC4 Unused
	Callback callback;				// 0xC8 Move scrollThumb function callback
	bool isBeingPressed;			// 0xD0 Note : only on the scrolltrack background, not on the thumb
	char unknown24;					// 0xD1 padding byte, probably
	int16_t mousePositionPressing;	// 0xD2
	char unknown25[12];				// 0xD4
};
static_assert(sizeof(TEWScrollBarTrack) == 0xE0, "TEWScrollBarTrack does not have a size of 0xE0.");

#pragma pack(pop)
