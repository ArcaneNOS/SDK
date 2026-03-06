#include "ScrollBar.h"

#include <cmath>

namespace
{
	void __fastcall onScroll(ScrollBar::IndexType index, TEWScrollBarTrack* scrollTrack)
	{
		ScrollBar::SubCallback cb = *reinterpret_cast<ScrollBar::SubCallback*>(scrollTrack->getCallback().getArg());
		cb(index);
	}

	void onPreviousButton(void* _, TEWGraphicButtonWidget* button)
	{
		(void)_;
		if (button == nullptr)
			return;

		auto* scrollBar = reinterpret_cast<ScrollBar*>(button->getCallback().getArg());
		if (scrollBar != nullptr)
			scrollBar->SetCurrentIndex(static_cast<ScrollBar::IndexType>(scrollBar->GetCurrentIndex() - 1), true);
	}

	void onNextButton(void* _, TEWGraphicButtonWidget* button)
	{
		(void)_;
		if (button == nullptr)
			return;

		auto* scrollBar = reinterpret_cast<ScrollBar*>(button->getCallback().getArg());
		if (scrollBar != nullptr)
			scrollBar->SetCurrentIndex(static_cast<ScrollBar::IndexType>(scrollBar->GetCurrentIndex() + 1), true);
	}
}

ScrollBar::ScrollBar(TLBSWidget* Parent, Border BorderWidget, SubCallback Cb, IndexType MaxSimultaneousShownItems) noexcept
	: maxSimultaneousShownItems(MaxSimultaneousShownItems)
{
	directCb = Cb;
	cb = SubCallback([this, Cb](IndexType index)
	{
		if (index < 0 || index == lastIndex || !canScroll())
			return;
		lastIndex = index;
		Cb(index);
	});

	scrollBar = new TEWScrollBar(Parent, BorderWidget, Callback(onScroll, &cb));

	scrollThumb = new TEWScrollBarThumb();
	scrollThumb->setWidgetBorder(Border(0, 0, 17, 37));
	scrollThumb->setWidgetBgra(Bgra(255, 255, 255, 255));
	scrollThumb->setImageData(ImageData(1593835568, 512, 512, new PictureDisplayer(
	{
		PictureView(476, 361, 17, 7),
		PictureView(476, 356, 17, 5),
		PictureView(476, 368, 17, 6),
	})));
	scrollThumb->setImagePadding(ImagePadding(17, 26, 17, 31, 0, 5, 0, 6));

	scrollTrack = new TEWScrollBarTrack(
		scrollBar,
		Border(0, 18, 17, scrollBar->getBorder().getHeight() - 34),
		ImageData(1593835568, 512, 512, new PictureDisplayer(
		{
			PictureView(507, 401, 3, 1),
			PictureView(506, 400, 1, 1),
			PictureView(507, 400, 3, 1),
			PictureView(510, 400, 1, 1),
			PictureView(510, 401, 1, 1),
			PictureView(510, 402, 1, 1),
			PictureView(507, 402, 3, 1),
			PictureView(506, 402, 1, 1),
			PictureView(506, 401, 1, 1),
		})),
		ImagePadding(15, scrollBar->getBorder().getHeight() - 18 - 2, 16, scrollBar->getBorder().getHeight() - 18 - 1, 1, 1, 1, 1),
		Callback(onScroll, &cb),
		scrollThumb
	);
	scrollTrack->setUnknown15(4);
	scrollThumb->setWidgetParent(scrollTrack);

	buttonNext = new TEWGraphicButtonWidget(
		scrollBar,
		Border(0, 0, 17, 18),
		Bgra(255, 255, 255, 255),
		ImageData(1593835568, 512, 512, new PictureDisplayer(
		{
			PictureView(476, 332, 17, 18),
		})),
		ImagePadding(),
		Callback(onPreviousButton, this),
		0, 1
	);

	buttonPrevious = new TEWGraphicButtonWidget(
		scrollBar,
		Border(0, scrollBar->getBorder().getHeight() - 17, 17, 18),
		Bgra(255, 255, 255, 255),
		ImageData(1593835568, 512, 512, new PictureDisplayer(
		{
			PictureView(476, 381, 17, 18),
		})),
		ImagePadding(),
		Callback(onNextButton, this),
		0, 1
	);

	scrollBar->addWidget(scrollTrack);
	scrollBar->addWidget(buttonNext);
	scrollBar->addWidget(buttonPrevious);

	scrollBar->setScrollTrack(scrollTrack);
	scrollBar->setNextButton(buttonNext);
	scrollBar->setPreviousButton(buttonPrevious);

	Parent->addWidget(scrollBar);

	scrollThumb->setVisible(false);
	scrollTrack->setVisible(true);
	buttonNext->setVisible(true);
	buttonPrevious->setVisible(true);
	scrollBar->setVisible(true);
}

void ScrollBar::SetCurrentItemsNumber(IndexType Value) noexcept
{
	currentItemsNumber = Value;
	auto actualIndex = currentItemsNumber - maxSimultaneousShownItems;
	if (actualIndex < 0)
		actualIndex = 0;

	scrollTrack->setCurrentMaxIndex(actualIndex);
	updateScrollStep();
	updateScrollThumbPadding();
	SetCurrentIndex(scrollTrack->getCurrentIndex(), false);
}

void ScrollBar::SetCurrentIndex(IndexType Value, bool Notify) noexcept
{
	if (scrollTrack == nullptr)
		return;

	const IndexType currentIndex = scrollTrack->getCurrentIndex();
	IndexType clamped = Value;
	if (clamped < 0)
		clamped = 0;

	const IndexType maxIndex = scrollTrack->getCurrentMaxIndex();
	if (clamped > maxIndex)
		clamped = maxIndex;

	scrollTrack->setCurrentIndex(clamped);
	lastIndex = clamped;
	updateScrollThumbPosition();

	if (Notify && clamped != currentIndex)
		emitIndexChanged(clamped);
}

void ScrollBar::updateScrollStep()
{
	if (!canScroll())
	{
		scrollThumb->setVisible(false);
		scrollTrack->setScrollStep(0.f);
		scrollTrack->setCurrentIndex(0);
		return;
	}

	float trackSize = static_cast<float>(scrollTrack->getBorder().getHeight());
	float thumbSize = static_cast<float>(scrollThumb->getBorder().getHeight());
	int16_t nbMaxItem = scrollTrack->getCurrentMaxIndex();
	float scrollStep = (trackSize - thumbSize) / static_cast<float>(nbMaxItem);
	scrollTrack->setScrollStep(scrollStep);

	scrollThumb->setVisible(true);
}

void ScrollBar::updateScrollThumbPadding()
{
	// TODO
	// 4a4298
}

void ScrollBar::updateScrollThumbPosition()
{
	if (scrollThumb == nullptr || scrollTrack == nullptr)
		return;

	if (!canScroll())
	{
		scrollThumb->setWidgetPosition(0, 0);
		return;
	}

	const int travel = scrollTrack->getBorder().getHeight() - scrollThumb->getBorder().getHeight();
	const int maxIndex = (std::max)(1, static_cast<int>(scrollTrack->getCurrentMaxIndex()));
	const int y = static_cast<int>(std::lround((static_cast<float>(travel) * static_cast<float>(scrollTrack->getCurrentIndex())) / static_cast<float>(maxIndex)));
	scrollThumb->setWidgetPosition(0, static_cast<int16_t>(y));
}

void ScrollBar::emitIndexChanged(IndexType index) noexcept
{
	if (directCb)
		directCb(index);
}

bool ScrollBar::canScroll()
{
	return currentItemsNumber > maxSimultaneousShownItems;
}
