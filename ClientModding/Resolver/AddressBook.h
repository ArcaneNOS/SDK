#pragma once
#include "AddressId.h"
#include "Resolver.h"
#include "PatternRegistry.h"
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

		Logger::Success("Successfully initialized");
		return true;
	}

	uintptr_t GetRaw(AddressId id) const
	{
		return entries[(uint32_t)id].raw;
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
};
