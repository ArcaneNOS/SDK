#include "ServChanManager.h"
#include "../../../../Resolver/AddressBook.h"

ServChanManager::ServChanManager(const ServChanManagerConfig& Config) noexcept
	: Manager(Config, "ServChanManager")
{}

bool ServChanManager::initialize() noexcept
{
	address = AddressBook::Get().GetResolved(AddressId::Data_ServChan);
	if (address == NULL)
	{
		Logger::Error("Failed resolving ServChan address");
		return false;
	}
	Logger::Log("address = %x", address);

	Logger::Success("Successfully initialized");
	return true;
}

bool ServChanManager::unload() noexcept
{
	return true;
}

void ServChanManager::tick() noexcept
{}

short ServChanManager::GetServer() noexcept
{
	return (*(uintptr_t*)address & 0xff);
}

short ServChanManager::GetChannel() noexcept
{
	return ((*(uintptr_t*)address >> 0x10) & 0xff);
}
