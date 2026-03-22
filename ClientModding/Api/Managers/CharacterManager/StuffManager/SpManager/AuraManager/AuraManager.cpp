#include "AuraManager.h"
#include "DefaultAura.h"
#include "../../../../../../MemoryHelper/Patch.h"
#include "../../../../../../Resolver/AddressBook.h"
#include "../../../../../DelphiClasses/TNTSpecialDragonFx.h"

namespace
{
	uintptr_t jmpback;
	levelToId auras;

	void __stdcall aurasDisplay(TNTSpecialDragonFx* aura, auraLevel level)
	{
		//Logger::Log("aura: %x level:%d", aura, level);
		if (auras.count(level) == 0)
		{
			aura->setWeirdCounter(-1);
			aura->setAuraStyle(-1);
			return;
		}

		aura->setAuraStyle(auras[level]);
		return;
	}

	void __declspec(naked) hk_aurasDisplay() noexcept
	{
		__asm
		{
			pushad;
			pushfd;

			// New client ABI at the hook point: EBX=aura fx, ECX=level.
			push ecx;
			push ebx;

			call aurasDisplay;

			popfd;
			popad;

			jmp jmpback;
		}
	}
}

AuraManager::AuraManager(const AuraManagerConfig& Config) noexcept
	: Manager(Config, "AuraManager")
{
	// First additionalAuras then defaultAuras
	auras = config.AdditionalAuras;
	auras.merge(defaultAuras);
}

bool AuraManager::initialize() noexcept
{
	auto patternAddrAura = (void*)AddressBook::Get().GetRaw(AddressId::Hook_AuraDisplay);
	if (patternAddrAura == nullptr)
	{
		Logger::Error("Failed scanning pattern");
		return false;
	}
	Logger::Log("patternAddrAura = %x", patternAddrAura);

	if (!Hook((BYTE*)patternAddrAura, (BYTE*)hk_aurasDisplay, 9))
	{
		Logger::Error("Failed hooking");
		return false;
	}

	jmpback = AddressBook::Get().GetRaw(AddressId::Hook_AuraJmpback);
	if (jmpback == NULL)
	{
		Logger::Error("Failed scanning pattern");
		return false;
	}
	Logger::Log("jmpback = %x", jmpback);

	Logger::Success("Successfully initialized");
	return true;
}

bool AuraManager::unload() noexcept
{
	return false; // todo
}

void AuraManager::tick() noexcept
{}
