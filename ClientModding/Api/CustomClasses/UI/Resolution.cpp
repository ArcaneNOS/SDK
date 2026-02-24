#include "Resolution.h"

constexpr int HOOK_SIZE = 30;
DWORD jmpBackAddy;
WindowBase* windowBase;
std::vector <ScreenResolution> resolutions;

void __declspec(naked) resolutionHook()
{
	__asm
	{
		pushad;
		pushfd;
	}

	int buttonID;

	__asm
	{
		mov buttonID, edx;
	}

	if (buttonID < resolutions.size())
	{
		windowBase->x = resolutions[buttonID].x;
		windowBase->y = resolutions[buttonID].y;
	}

	__asm
	{
		popfd;
		popad;
		jmp jmpBackAddy;
	}
}

Resolution::Resolution()
{
	return;
	getAddresses();

	resolutions =
	{
		ScreenResolution(800, 600),
		ScreenResolution(1024, 768),
		ScreenResolution(1280, 1024),
		ScreenResolution(1280, 800),
		ScreenResolution(1440, 900),
		ScreenResolution(1024, 700),
		ScreenResolution(1680, 1050),
		ScreenResolution(1920, 1080),
	};
}

void Resolution::SetResolution(int resolutionID)
{
	DWORD callAddy = funcAddy;
	DWORD TGameRootWidget = TGameRootWidgetPtr;

	__asm
	{
		mov eax, TGameRootWidget;
		mov edx, resolutionID;
		call callAddy;
	}
}

void Resolution::getAddresses()
{
	windowBase = (WindowBase*)AddressBook::Get().GetResolved(AddressId::Res_WindowBase);

	funcAddy = (DWORD)AddressBook::Get().GetRaw(AddressId::Res_FuncAddy);

	checkAddress = (DWORD)AddressBook::Get().GetRaw(AddressId::Res_CheckAddress);

	hookAddy = (DWORD)AddressBook::Get().GetRaw(AddressId::Res_HookAddy);

	PatchSingleByte((BYTE*)checkAddress, (BYTE)'\x20'); // Set number of max resolutions to 0x20 = 32
	Hook((void*)hookAddy, resolutionHook, HOOK_SIZE);
	jmpBackAddy = hookAddy + HOOK_SIZE;

	TGameRootWidgetPtr = (DWORD)NewCharacterStandardInfoWidget::getInstance().getGameRootWidget();
}
