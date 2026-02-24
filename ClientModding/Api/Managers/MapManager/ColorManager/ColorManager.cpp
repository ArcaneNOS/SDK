#include "ColorManager.h"
#include "../../../../Resolver/AddressBook.h"

ColorManager::ColorManager(const ColorManagerConfig& Config) noexcept
	: Manager(Config, "ColorManager")
{}

bool ColorManager::initialize() noexcept
{
	if (!initializeFog())
		return false;
	if (!initializeObject())
		return false;

	Logger::Success("Successfully initialized");
	return true;
}

bool ColorManager::unload() noexcept
{
	return true;
}

void ColorManager::tick() noexcept
{}

bool ColorManager::initializeFog() noexcept
{
	fogAddress = AddressBook::Get().GetResolved(AddressId::Data_ColorFog);
	if (fogAddress == NULL)
	{
		Logger::Error("Failed resolving ColorFog address");
		return false;
	}
	Logger::Log("fogAddress = %x", fogAddress);

	return true;
}

bool ColorManager::initializeObject() noexcept
{
	objectAddress = AddressBook::Get().GetResolved(AddressId::Data_ColorObject);
	if (objectAddress == NULL)
	{
		Logger::Error("Failed resolving ColorObject address");
		return false;
	}
	Logger::Log("objectAddress = %x", objectAddress);

	return true;
}

void ColorManager::SetFirstFogIntensity(float Value) noexcept
{
	*(float*)(fogAddress + 0x08) = Value;
}

void ColorManager::SetSecondFogIntensity(float Value) noexcept
{
	*(float*)(fogAddress + 0x0C) = Value;
}

void ColorManager::SetFogBlue(uint8_t Blue) noexcept
{
	*(uint8_t*)(fogAddress + 0x00) = Blue;
}

void ColorManager::SetFogGreen(uint8_t Green) noexcept
{
	*(uint8_t*)(fogAddress + 0x01) = Green;
}

void ColorManager::SetFogRed(uint8_t Red) noexcept
{
	*(uint8_t*)(fogAddress + 0x02) = Red;
}

void ColorManager::SetObjectRed(float Red) noexcept
{
	*(float*)(objectAddress + 0x04) = Red;
}

void ColorManager::SetObjectGreen(float Green) noexcept
{
	*(float*)(objectAddress + 0x08) = Green;
}

void ColorManager::SetObjectBlue(float Blue) noexcept
{
	*(float*)(objectAddress + 0x0C) = Blue;
}

void ColorManager::SetObjectRedDelta(float Red) noexcept
{
	*(float*)(objectAddress + 0x24) = Red;
}

void ColorManager::SetObjectGreenDelta(float Green) noexcept
{
	*(float*)(objectAddress + 0x28) = Green;
}

void ColorManager::SetObjectBlueDelta(float Blue) noexcept
{
	*(float*)(objectAddress + 0x2C) = Blue;
}
