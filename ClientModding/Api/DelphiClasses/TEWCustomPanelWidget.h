#pragma once
#include "TEWMoveWidget.h"
#include "../Properties/Graphical/ImagePadding.h"
#pragma pack(push, 1)

/* TODO :
* Find unknowns
*/

class TEWCustomPanelWidget : public TEWMoveWidget
{
public:
	explicit TEWCustomPanelWidget() {} // Allows deep copy
	TEWCustomPanelWidget(uint32_t VTable, int8_t EvenThing, TLBSWidget* Parent, TLBSWidgetList* Childs, Border Border)
		: TEWMoveWidget(VTable, EvenThing, Parent, Childs, Border)
	{}

	TEWCustomPanelWidget(TLBSWidget* Parent, Border Border, ImageData PanelImage, ImagePadding ImagePadding, int VTable = ClassSearcher::GetClassInfoFromName("TEWCustomPanelWidget").GetVTable())
		: TEWMoveWidget(VTable
		, 0x01, Parent, nullptr, Border)
		, panelFillColor(0xF0, 0xF0, 0xF0, 0xFF)
		, panelBorderColor(0x5F, 0x5F, 0x5F, 0xFF)
		, imagePadding(ImagePadding)
	{
		setImageData(PanelImage);
		unknown15 = 5;
		nbUsablePictureViews = static_cast<uint8_t>(PanelImage.getNbPictureViews());
	}

	void incrementSize(int16_t incX, int16_t incY)
	{
		TLBSWidget::incrementSize(incX, incY);
		imagePadding.setWidthMiddle(imagePadding.getWidthMiddle() + incX);
		imagePadding.setPosRight(imagePadding.getPosRight() + incX);
		imagePadding.setHeightMiddle(imagePadding.getHeightMiddle() + incY);
		imagePadding.setPosBot(imagePadding.getPosBot() + incY);
	}

	void setImagePadding(ImagePadding ImagePadding) { imagePadding = ImagePadding; }
	ImagePadding getImagePadding() const { return imagePadding; }
	void setUnknown15(char value) { unknown15 = value; }
	void setPanelFillColor(Bgra color) { panelFillColor = color; }
	void setPanelBorderColor(Bgra color) { panelBorderColor = color; }
	void setPanelImageData(ImageData PanelImage)
	{
		setImageData(PanelImage);
		nbUsablePictureViews = static_cast<uint8_t>(PanelImage.getNbPictureViews());
	}

protected:
	char unknown15;							// 0x88
	Bgra panelFillColor;					// 0x89 - panel background fill color
	Bgra panelBorderColor;					// 0x8D - panel border/edge color
	ImagePadding imagePadding;				// 0x91
	char unknown17[9];						// 0xA1
	uint8_t nbUsablePictureViews;			// 0xAA Holds how many views this object will use
	char unknown18;							// 0xAB
};
static_assert(sizeof(TEWCustomPanelWidget) == 0xAC, "TEWCustomPanelWidget does not have a size of 0xAC.");

#pragma pack(pop)
