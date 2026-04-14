#pragma once
#include "AddressId.h"
#include "Resolver.h"
#include "PatternRegistry.h"
#include "SingletonScanner.h"
#include "IATScanner.h"
#include "VmtMethodResolver.h"
#include "../Api/DelphiClasses/ClassSearcher.h"
#include "../Utils/Logger.h"
#include <cstdint>
#include <array>

class AddressBook
{
public:
	static AddressBook& Get()
	{
		static AddressBook instance;
		return instance;
	}

	bool Initialize()
	{
		auto _ = Logger::PushPopModuleName("AddressBook");

		const auto* registryEntries = PatternRegistry::GetEntries();
		uint32_t count = PatternRegistry::GetEntryCount();

		// Pass 1: resolve patterns WITHOUT dependencies (startAfter == _COUNT)
		for (uint32_t i = 0; i < count; i++)
		{
			const auto& entry = registryEntries[i];
			if (entry.pattern.startAfter != AddressId::_COUNT)
				continue;

			auto* raw = Resolver::ResolveBytePattern(entry.pattern);
			if (raw == nullptr)
			{
				if (entry.required)
				{
					Logger::Error("REQUIRED pattern failed: %s", entry.name);
					return false;
				}
				Logger::Log("Optional pattern not found: %s", entry.name);
				continue;
			}

			entries[(uint32_t)entry.id].raw = (uintptr_t)raw;
			entries[(uint32_t)entry.id].derefDepth = entry.derefDepth;
			Logger::Log("%s = %x (deref=%d)", entry.name, (uintptr_t)raw, entry.derefDepth);
		}

		// Pass 2: resolve patterns WITH dependencies (startAfter != _COUNT)
		for (uint32_t i = 0; i < count; i++)
		{
			const auto& entry = registryEntries[i];
			if (entry.pattern.startAfter == AddressId::_COUNT)
				continue;

			uintptr_t startAddr = entries[(uint32_t)entry.pattern.startAfter].raw;
			if (startAddr == 0)
			{
				if (entry.required)
				{
					Logger::Error("REQUIRED pattern dependency not resolved: %s (depends on id=%u)", entry.name, (uint32_t)entry.pattern.startAfter);
					return false;
				}
				Logger::Log("Optional pattern skipped (dependency missing): %s", entry.name);
				continue;
			}

			auto* raw = Resolver::ResolveBytePattern(entry.pattern, (uint32_t)startAddr);
			if (raw == nullptr)
			{
				if (entry.required)
				{
					Logger::Error("REQUIRED pattern failed: %s (startAfter=%x)", entry.name, startAddr);
					return false;
				}
				Logger::Log("Optional pattern not found: %s", entry.name);
				continue;
			}

			entries[(uint32_t)entry.id].raw = (uintptr_t)raw;
			entries[(uint32_t)entry.id].derefDepth = entry.derefDepth;
			Logger::Log("%s = %x (deref=%d, startAfter=%x)", entry.name, (uintptr_t)raw, entry.derefDepth, startAddr);
		}

		// Pass 3: resolve VMT method + offset entries (if any)
		ResolveVmtMethods();

		Logger::Success("Successfully initialized");
		return true;
	}

	// Resolve singletons via VMT xref in .data section.
	// Must be called AFTER game objects are created (OnFreeNostaleSplash),
	// because singletons don't exist yet during OnShowNostaleSplash.
	bool ResolveSingletons()
	{
		auto _ = Logger::PushPopModuleName("AddressBook::ResolveSingletons");

		const auto* singletons = PatternRegistry::GetSingletonEntries();
		uint32_t count = PatternRegistry::GetSingletonEntryCount();
		uint32_t resolved = 0;

		for (uint32_t i = 0; i < count; i++)
		{
			const auto& entry = singletons[i];

			const auto& classInfo = ClassSearcher::GetClassInfoFromName(entry.className);
			uintptr_t vmt = classInfo.GetVTable();
			if (vmt == 0)
			{
				Logger::Error("VMT not found for class: %s", entry.className);
				continue;
			}

			uintptr_t global = SingletonScanner::FindGlobalForVmt(vmt, entry.indirection);
			if (global == 0)
			{
				Logger::Error("Global not found for %s (vmt=%x, indirection=%d)", entry.name, vmt, entry.indirection);
				continue;
			}

			entries[(uint32_t)entry.id].raw = global;
			entries[(uint32_t)entry.id].derefDepth = entry.indirection;
			Logger::Log("%s = %x (vmt=%x, indirection=%d)", entry.name, global, vmt, entry.indirection);
			resolved++;
		}

		Logger::Success("Resolved %u/%u singletons via VMT scan", resolved, count);
		return resolved == count;
	}

	// Resolve addresses via IAT xrefs (import table tracing).
	bool ResolveIATXrefs()
	{
		auto _ = Logger::PushPopModuleName("AddressBook::ResolveIATXrefs");

		const auto* iatEntries = PatternRegistry::GetIATXrefEntries();
		uint32_t count = PatternRegistry::GetIATXrefEntryCount();

		if (count == 0)
		{
			Logger::Log("No IAT xref entries to resolve");
			return true;
		}

		uint32_t resolved = 0;

		for (uint32_t i = 0; i < count; i++)
		{
			const auto& entry = iatEntries[i];

			uintptr_t iatSlot = IATScanner::FindIATSlot(entry.dllName, entry.funcName);
			if (iatSlot == 0)
			{
				Logger::Error("IAT slot not found: %s!%s", entry.dllName, entry.funcName);
				continue;
			}

			auto xrefs = IATScanner::FindXrefsToIAT(iatSlot);
			if (xrefs.empty() || entry.xrefIndex >= xrefs.size())
			{
				Logger::Error("IAT xref not found for %s (slot=%x, xrefIndex=%d, found=%zu)",
					entry.name, iatSlot, entry.xrefIndex, xrefs.size());
				continue;
			}

			uintptr_t addr = xrefs[entry.xrefIndex];
			if (entry.findFuncStart)
			{
				uintptr_t funcStart = IATScanner::FindFunctionStart(addr);
				if (funcStart == 0)
				{
					Logger::Error("Function start not found for %s (xref=%x)", entry.name, addr);
					continue;
				}
				addr = funcStart;
			}

			entries[(uint32_t)entry.id].raw = addr;
			entries[(uint32_t)entry.id].derefDepth = 0;
			Logger::Log("%s = %x (IAT: %s!%s)", entry.name, addr, entry.dllName, entry.funcName);
			resolved++;
		}

		Logger::Success("Resolved %u/%u IAT xref entries", resolved, count);
		return resolved == count;
	}

	uintptr_t GetRaw(AddressId id) const
	{
		return entries[(uint32_t)id].raw;
	}

	bool RefreshPattern(AddressId id)
	{
		auto _ = Logger::PushPopModuleName("AddressBook::RefreshPattern");

		const auto* entry = PatternRegistry::Find(id);
		if (entry == nullptr)
		{
			Logger::Error("Pattern entry not found for id=%u", (uint32_t)id);
			return false;
		}

		uint32_t startAddr = 0;
		if (entry->pattern.startAfter != AddressId::_COUNT)
		{
			startAddr = (uint32_t)entries[(uint32_t)entry->pattern.startAfter].raw;
			if (startAddr == 0)
			{
				Logger::Error("Cannot refresh %s because dependency id=%u is unresolved",
					entry->name,
					(uint32_t)entry->pattern.startAfter);
				return false;
			}
		}

		auto* raw = Resolver::ResolveBytePattern(entry->pattern, startAddr);
		if (raw == nullptr)
		{
			Logger::Error("Pattern refresh failed: %s", entry->name);
			return false;
		}

		entries[(uint32_t)entry->id].raw = (uintptr_t)raw;
		entries[(uint32_t)entry->id].derefDepth = entry->derefDepth;
		Logger::Log("%s refreshed = %x (deref=%d)", entry->name, (uintptr_t)raw, entry->derefDepth);
		return true;
	}

	uintptr_t GetResolved(AddressId id) const
	{
		const auto& e = entries[(uint32_t)id];
		if (e.raw == 0)
			return 0;
		return Resolver::ApplyDeref(e.raw, e.derefDepth);
	}

	template<typename T>
	T Get(AddressId id) const
	{
		return reinterpret_cast<T>(GetResolved(id));
	}

private:
	AddressBook() = default;

	struct Entry {
		uintptr_t raw = 0;
		uint8_t derefDepth = 0;
	};

	std::array<Entry, (uint32_t)AddressId::_COUNT> entries{};

	// Resolve VMT method + offset entries.
	void ResolveVmtMethods()
	{
		const auto* vmtEntries = PatternRegistry::GetVmtMethodEntries();
		uint32_t count = PatternRegistry::GetVmtMethodEntryCount();

		if (count == 0)
			return;

		auto _ = Logger::PushPopModuleName("AddressBook::ResolveVmtMethods");
		uint32_t resolved = 0;

		for (uint32_t i = 0; i < count; i++)
		{
			const auto& entry = vmtEntries[i];

			uintptr_t hookPoint = VmtMethodResolver::ResolveHookPoint(
				entry.className, entry.vmtIndex, entry.offset);

			if (hookPoint == 0)
			{
				Logger::Error("VMT method not found: %s (%s, index=%d, offset=%d)",
					entry.name, entry.className, entry.vmtIndex, entry.offset);
				continue;
			}

			// Only set if not already resolved by byte pattern (byte pattern takes priority)
			if (entries[(uint32_t)entry.id].raw == 0)
			{
				entries[(uint32_t)entry.id].raw = hookPoint;
				entries[(uint32_t)entry.id].derefDepth = 0;
				Logger::Log("%s = %x (VMT: %s[%d]+%d)", entry.name, hookPoint,
					entry.className, entry.vmtIndex, entry.offset);
				resolved++;
			}
			else
			{
				Logger::Log("%s already resolved by pattern, VMT gives %x", entry.name, hookPoint);
			}
		}

		Logger::Success("Resolved %u/%u VMT method entries", resolved, count);
	}
};
