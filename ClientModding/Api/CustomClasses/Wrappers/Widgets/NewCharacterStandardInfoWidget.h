#pragma once
#include <cstdint>
#include "../../../DelphiClasses/TNTNewCharacterStandardInfoWidget.h"
#include "../../../DelphiClasses/TGameRootWidget.h"

/**
 * @brief Singleton wrapper around the game TNTNewCharacterStandardInfoWidget structure.
 */
class NewCharacterStandardInfoWidget
{
public:
	NewCharacterStandardInfoWidget(NewCharacterStandardInfoWidget& other) = delete;
	void operator=(const NewCharacterStandardInfoWidget& other) = delete;
	static NewCharacterStandardInfoWidget& getInstance();
	static bool patchConstructorLayout();
	void tick();

	TGameRootWidget* getGameRootWidget();

private:
	NewCharacterStandardInfoWidget();
	void getAddresses();
	uint8_t getCurrentTabIndex() const;

	/**
	 * @brief Make changes to create our custom widget.
	 */
	void makeBeautiful();
	void makeMainWidgetBeautiful();
	void makeCharacterWidgetBeautiful();
	void makeCompanionWidgetsBeautiful();

private:
	TNTNewCharacterStandardInfoWidget* characterStandardInfoWidget;
	uintptr_t beautifiedWidget;
};
