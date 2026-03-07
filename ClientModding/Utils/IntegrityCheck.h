#pragma once

#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
#pragma comment(lib, "bcrypt.lib")

#include "SecurityFailure.h"

namespace IntegrityCheck
{
	struct RelocationSpan
	{
		uint32_t offset;
		uint32_t size;
	};

	struct ProtectedModuleState
	{
		uintptr_t textBase;
		uint32_t verifySize;
		uint32_t relocationCount;
		uint32_t guard;
		uint32_t guardMirror;
		uint8_t expectedHash[32];
		uint8_t expectedHashMirror[32];
	};

	static void* g_selfState = nullptr;

	static const RelocationSpan* GetRelocations(const ProtectedModuleState* state)
	{
		return reinterpret_cast<const RelocationSpan*>(reinterpret_cast<const uint8_t*>(state) + sizeof(ProtectedModuleState));
	}

	static bool HashSha256(const uint8_t* data, size_t len, uint8_t out[32])
	{
		BCRYPT_ALG_HANDLE hAlg = nullptr;
		BCRYPT_HASH_HANDLE hHash = nullptr;
		PUCHAR hashObject = nullptr;
		ULONG hashObjectSize = 0;
		ULONG result = 0;
		bool success = false;

		NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
		if (status != 0)
			return false;

		status = BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH,
			reinterpret_cast<PUCHAR>(&hashObjectSize), sizeof(hashObjectSize), &result, 0);
		if (status != 0 || hashObjectSize == 0)
		{
			BCryptCloseAlgorithmProvider(hAlg, 0);
			return false;
		}

		hashObject = static_cast<PUCHAR>(HeapAlloc(GetProcessHeap(), 0, hashObjectSize));
		if (!hashObject)
		{
			BCryptCloseAlgorithmProvider(hAlg, 0);
			return false;
		}

		status = BCryptCreateHash(hAlg, &hHash, hashObject, hashObjectSize, nullptr, 0, 0);
		if (status == 0)
			status = BCryptHashData(hHash, const_cast<PUCHAR>(data), static_cast<ULONG>(len), 0);
		if (status == 0)
			status = BCryptFinishHash(hHash, out, 32, 0);

		success = (status == 0);

		if (hHash)
			BCryptDestroyHash(hHash);
		if (hashObject)
		{
			SecureZeroMemory(hashObject, hashObjectSize);
			HeapFree(GetProcessHeap(), 0, hashObject);
		}
		BCryptCloseAlgorithmProvider(hAlg, 0);
		return success;
	}

	static bool ReadModuleFile(HMODULE hMod, std::vector<uint8_t>& outBytes)
	{
		wchar_t path[MAX_PATH] = {};
		DWORD pathLen = GetModuleFileNameW(hMod, path, MAX_PATH);
		if (pathLen == 0 || pathLen >= MAX_PATH)
			return false;

		HANDLE hFile = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
			nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (hFile == INVALID_HANDLE_VALUE)
			return false;

		LARGE_INTEGER fileSize = {};
		if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart <= 0 || fileSize.QuadPart > 256LL * 1024 * 1024)
		{
			CloseHandle(hFile);
			return false;
		}

		outBytes.resize(static_cast<size_t>(fileSize.QuadPart));
		DWORD read = 0;
		bool ok = ReadFile(hFile, outBytes.data(), static_cast<DWORD>(outBytes.size()), &read, nullptr) == TRUE
			&& read == outBytes.size();
		CloseHandle(hFile);
		if (!ok)
			outBytes.clear();
		return ok;
	}

	static bool GetLoadedTextSection(HMODULE hMod, uintptr_t& outBase, uint32_t& outSize, uint32_t& outRva)
	{
		auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(hMod);
		if (dos->e_magic != IMAGE_DOS_SIGNATURE)
			return false;

		auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const uint8_t*>(hMod) + dos->e_lfanew);
		if (nt->Signature != IMAGE_NT_SIGNATURE)
			return false;

		auto* section = IMAGE_FIRST_SECTION(nt);
		for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i)
		{
			if (memcmp(section[i].Name, ".text", 5) == 0)
			{
				outBase = reinterpret_cast<uintptr_t>(hMod) + section[i].VirtualAddress;
				outSize = section[i].Misc.VirtualSize ? section[i].Misc.VirtualSize : section[i].SizeOfRawData;
				outRva = section[i].VirtualAddress;
				return outSize > 0;
			}
		}
		return false;
	}

	static bool GetDiskNtHeaders(const std::vector<uint8_t>& fileBytes, const IMAGE_NT_HEADERS*& outNt)
	{
		if (fileBytes.size() < sizeof(IMAGE_DOS_HEADER))
			return false;

		auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(fileBytes.data());
		if (dos->e_magic != IMAGE_DOS_SIGNATURE)
			return false;

		if (dos->e_lfanew <= 0 || static_cast<size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS) > fileBytes.size())
			return false;

		auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(fileBytes.data() + dos->e_lfanew);
		if (nt->Signature != IMAGE_NT_SIGNATURE)
			return false;

		outNt = nt;
		return true;
	}

	static bool RvaToFileOffset(const std::vector<uint8_t>& fileBytes, uint32_t rva, size_t& outOffset)
	{
		const IMAGE_NT_HEADERS* nt = nullptr;
		if (!GetDiskNtHeaders(fileBytes, nt))
			return false;

		auto* section = IMAGE_FIRST_SECTION(nt);
		for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i)
		{
			uint32_t sectionVa = section[i].VirtualAddress;
			uint32_t rawSize = section[i].SizeOfRawData;
			uint32_t virtualSize = section[i].Misc.VirtualSize ? section[i].Misc.VirtualSize : rawSize;
			uint32_t sectionSpan = rawSize > virtualSize ? rawSize : virtualSize;
			if (rva < sectionVa || rva >= sectionVa + sectionSpan)
				continue;

			uint32_t delta = rva - sectionVa;
			if (delta >= rawSize)
				return false;

			size_t fileOffset = static_cast<size_t>(section[i].PointerToRawData) + delta;
			if (fileOffset >= fileBytes.size())
				return false;

			outOffset = fileOffset;
			return true;
		}

		return false;
	}

	static bool GetDiskTextSection(const std::vector<uint8_t>& fileBytes, size_t& outRawOffset, uint32_t& outRawSize, uint32_t& outRva)
	{
		const IMAGE_NT_HEADERS* nt = nullptr;
		if (!GetDiskNtHeaders(fileBytes, nt))
			return false;

		auto* section = IMAGE_FIRST_SECTION(nt);
		for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i)
		{
			if (memcmp(section[i].Name, ".text", 5) == 0)
			{
				outRawOffset = section[i].PointerToRawData;
				outRawSize = section[i].SizeOfRawData;
				outRva = section[i].VirtualAddress;
				return outRawOffset < fileBytes.size() && outRawSize > 0;
			}
		}

		return false;
	}

	static void NormalizeRelocationSpans(std::vector<RelocationSpan>& spans)
	{
		if (spans.empty())
			return;

		std::sort(spans.begin(), spans.end(), [](const RelocationSpan& a, const RelocationSpan& b)
		{
			if (a.offset != b.offset)
				return a.offset < b.offset;
			return a.size < b.size;
		});

		std::vector<RelocationSpan> merged;
		merged.reserve(spans.size());

		RelocationSpan current = spans[0];
		for (size_t i = 1; i < spans.size(); ++i)
		{
			const RelocationSpan& next = spans[i];
			uint32_t currentEnd = current.offset + current.size;
			if (next.offset <= currentEnd)
			{
				uint32_t nextEnd = next.offset + next.size;
				if (nextEnd > currentEnd)
					current.size = nextEnd - current.offset;
				continue;
			}

			merged.push_back(current);
			current = next;
		}

		merged.push_back(current);
		spans.swap(merged);
	}

	static bool CollectRelocationSpans(const std::vector<uint8_t>& fileBytes, uint32_t textRva, uint32_t verifySize, std::vector<RelocationSpan>& outSpans)
	{
		const IMAGE_NT_HEADERS* nt = nullptr;
		if (!GetDiskNtHeaders(fileBytes, nt))
			return false;

		const IMAGE_DATA_DIRECTORY& relocDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
		if (relocDir.VirtualAddress == 0 || relocDir.Size < sizeof(IMAGE_BASE_RELOCATION))
			return true;

		uint32_t cursor = 0;
		while (cursor + sizeof(IMAGE_BASE_RELOCATION) <= relocDir.Size)
		{
			size_t blockOffset = 0;
			if (!RvaToFileOffset(fileBytes, relocDir.VirtualAddress + cursor, blockOffset))
				return false;

			if (blockOffset + sizeof(IMAGE_BASE_RELOCATION) > fileBytes.size())
				return false;

			auto* block = reinterpret_cast<const IMAGE_BASE_RELOCATION*>(fileBytes.data() + blockOffset);
			if (block->SizeOfBlock < sizeof(IMAGE_BASE_RELOCATION) || cursor + block->SizeOfBlock > relocDir.Size)
				return false;

			size_t entryCount = (block->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(WORD);
			size_t entriesOffset = blockOffset + sizeof(IMAGE_BASE_RELOCATION);
			if (entriesOffset + entryCount * sizeof(WORD) > fileBytes.size())
				return false;

			auto* entries = reinterpret_cast<const WORD*>(fileBytes.data() + entriesOffset);
			for (size_t i = 0; i < entryCount; ++i)
			{
				WORD entry = entries[i];
				WORD type = entry >> 12;
				WORD offset = entry & 0x0FFF;
				if (type == IMAGE_REL_BASED_ABSOLUTE)
					continue;

				uint32_t relocRva = block->VirtualAddress + offset;
				if (relocRva < textRva || relocRva >= textRva + verifySize)
					continue;

				uint32_t spanSize = 0;
				if (type == IMAGE_REL_BASED_HIGHLOW)
					spanSize = 4;
#if defined(IMAGE_REL_BASED_DIR64)
				else if (type == IMAGE_REL_BASED_DIR64)
					spanSize = 8;
#endif
				else
					continue;

				uint32_t textOffset = relocRva - textRva;
				if (textOffset + spanSize > verifySize)
					continue;

				outSpans.push_back({ textOffset, spanSize });
			}

			cursor += block->SizeOfBlock;
		}

		NormalizeRelocationSpans(outSpans);
		return true;
	}

	static bool CollectLoadedRelocationSpans(HMODULE hMod, uint32_t textRva, uint32_t verifySize, std::vector<RelocationSpan>& outSpans)
	{
		auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(hMod);
		if (dos->e_magic != IMAGE_DOS_SIGNATURE)
			return false;

		auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const uint8_t*>(hMod) + dos->e_lfanew);
		if (nt->Signature != IMAGE_NT_SIGNATURE)
			return false;

		const IMAGE_DATA_DIRECTORY& relocDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
		if (relocDir.VirtualAddress == 0 || relocDir.Size < sizeof(IMAGE_BASE_RELOCATION))
			return true;
		if (relocDir.VirtualAddress + relocDir.Size > nt->OptionalHeader.SizeOfImage)
			return false;

		const auto* relocBase = reinterpret_cast<const uint8_t*>(hMod) + relocDir.VirtualAddress;
		uint32_t cursor = 0;
		while (cursor + sizeof(IMAGE_BASE_RELOCATION) <= relocDir.Size)
		{
			auto* block = reinterpret_cast<const IMAGE_BASE_RELOCATION*>(relocBase + cursor);
			if (block->SizeOfBlock < sizeof(IMAGE_BASE_RELOCATION) || cursor + block->SizeOfBlock > relocDir.Size)
				return false;

			size_t entryCount = (block->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(WORD);
			auto* entries = reinterpret_cast<const WORD*>(reinterpret_cast<const uint8_t*>(block) + sizeof(IMAGE_BASE_RELOCATION));
			for (size_t i = 0; i < entryCount; ++i)
			{
				WORD entry = entries[i];
				WORD type = entry >> 12;
				WORD offset = entry & 0x0FFF;
				if (type == IMAGE_REL_BASED_ABSOLUTE)
					continue;

				uint32_t relocRva = block->VirtualAddress + offset;
				if (relocRva < textRva || relocRva >= textRva + verifySize)
					continue;

				uint32_t spanSize = 0;
				if (type == IMAGE_REL_BASED_HIGHLOW)
					spanSize = 4;
#if defined(IMAGE_REL_BASED_DIR64)
				else if (type == IMAGE_REL_BASED_DIR64)
					spanSize = 8;
#endif
				else
					continue;

				uint32_t textOffset = relocRva - textRva;
				if (textOffset + spanSize > verifySize)
					continue;

				outSpans.push_back({ textOffset, spanSize });
			}

			cursor += block->SizeOfBlock;
		}

		NormalizeRelocationSpans(outSpans);
		return true;
	}

	static void ApplyRelocationMask(std::vector<uint8_t>& data, const RelocationSpan* spans, uint32_t spanCount)
	{
		for (uint32_t i = 0; i < spanCount; ++i)
		{
			const RelocationSpan& span = spans[i];
			if (span.offset >= data.size())
				continue;

			size_t bytesToZero = span.size;
			if (span.offset + bytesToZero > data.size())
				bytesToZero = data.size() - span.offset;

			SecureZeroMemory(data.data() + span.offset, bytesToZero);
		}
	}

	static bool ValidateState(const ProtectedModuleState* state)
	{
		if (!state || state->verifySize == 0 || !state->textBase)
			return false;
		if (state->guardMirror != ~state->guard)
			return false;
		for (size_t i = 0; i < sizeof(state->expectedHash); ++i)
		{
			if (state->expectedHashMirror[i] != static_cast<uint8_t>(~state->expectedHash[i]))
				return false;
		}
		return true;
	}

	static bool SealModuleState(uintptr_t textBase, uint32_t verifySize, const std::vector<RelocationSpan>& relocations, const uint8_t expectedHash[32], ProtectedModuleState*& outState)
	{
		outState = nullptr;

		size_t allocSize = sizeof(ProtectedModuleState) + relocations.size() * sizeof(RelocationSpan);
		auto* state = static_cast<ProtectedModuleState*>(VirtualAlloc(nullptr, allocSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
		if (!state)
			return false;

		memset(state, 0, allocSize);
		state->textBase = textBase;
		state->verifySize = verifySize;
		state->relocationCount = static_cast<uint32_t>(relocations.size());
		state->guard = 0x5A13F17Bu ^ verifySize;
		state->guardMirror = ~state->guard;
		memcpy(state->expectedHash, expectedHash, sizeof(state->expectedHash));
		for (size_t i = 0; i < sizeof(state->expectedHash); ++i)
			state->expectedHashMirror[i] = static_cast<uint8_t>(~state->expectedHash[i]);

		if (!relocations.empty())
			memcpy(reinterpret_cast<uint8_t*>(state) + sizeof(ProtectedModuleState), relocations.data(), relocations.size() * sizeof(RelocationSpan));

		DWORD oldProtect = 0;
		if (!VirtualProtect(state, allocSize, PAGE_READONLY, &oldProtect))
		{
			VirtualFree(state, 0, MEM_RELEASE);
			return false;
		}

		outState = state;
		return true;
	}

	static bool CreateModuleState(HMODULE hMod, ProtectedModuleState*& outState)
	{
		outState = nullptr;

		uintptr_t textBase = 0;
		uint32_t loadedTextSize = 0;
		uint32_t loadedTextRva = 0;
		if (!GetLoadedTextSection(hMod, textBase, loadedTextSize, loadedTextRva))
			return false;

		std::vector<uint8_t> fileBytes;
		if (!ReadModuleFile(hMod, fileBytes))
			return false;

		size_t rawOffset = 0;
		uint32_t rawSize = 0;
		uint32_t diskTextRva = 0;
		if (!GetDiskTextSection(fileBytes, rawOffset, rawSize, diskTextRva))
			return false;

		uint32_t verifySize = rawSize < loadedTextSize ? rawSize : loadedTextSize;
		if (verifySize == 0 || rawOffset + verifySize > fileBytes.size())
			return false;
		if (diskTextRva != loadedTextRva)
			return false;

		std::vector<RelocationSpan> relocations;
		if (!CollectRelocationSpans(fileBytes, diskTextRva, verifySize, relocations))
			return false;

		std::vector<uint8_t> expectedBytes(fileBytes.begin() + rawOffset, fileBytes.begin() + rawOffset + verifySize);
		ApplyRelocationMask(expectedBytes, relocations.data(), static_cast<uint32_t>(relocations.size()));

		std::vector<uint8_t> runtimeBytes(verifySize);
		memcpy(runtimeBytes.data(), reinterpret_cast<const void*>(textBase), verifySize);
		ApplyRelocationMask(runtimeBytes, relocations.data(), static_cast<uint32_t>(relocations.size()));

		uint8_t expectedHash[32] = {};
		uint8_t runtimeHash[32] = {};
		if (!HashSha256(expectedBytes.data(), expectedBytes.size(), expectedHash) ||
			!HashSha256(runtimeBytes.data(), runtimeBytes.size(), runtimeHash))
		{
			return false;
		}

		if (memcmp(expectedHash, runtimeHash, sizeof(expectedHash)) != 0)
			return false;

		return SealModuleState(textBase, verifySize, relocations, expectedHash, outState);
	}

	static bool CreateRuntimeModuleState(HMODULE hMod, ProtectedModuleState*& outState)
	{
		outState = nullptr;

		uintptr_t textBase = 0;
		uint32_t loadedTextSize = 0;
		uint32_t loadedTextRva = 0;
		if (!GetLoadedTextSection(hMod, textBase, loadedTextSize, loadedTextRva))
			return false;

		std::vector<uint8_t> runtimeBytes(loadedTextSize);
		memcpy(runtimeBytes.data(), reinterpret_cast<const void*>(textBase), loadedTextSize);

		uint8_t runtimeHash[32] = {};
		if (!HashSha256(runtimeBytes.data(), runtimeBytes.size(), runtimeHash))
			return false;

		std::vector<RelocationSpan> relocations;
		return SealModuleState(textBase, loadedTextSize, relocations, runtimeHash, outState);
	}

	static bool VerifyModuleState(const ProtectedModuleState* state)
	{
		if (!ValidateState(state))
			return false;

		std::vector<uint8_t> runtimeBytes(state->verifySize);
		memcpy(runtimeBytes.data(), reinterpret_cast<const void*>(state->textBase), state->verifySize);
		ApplyRelocationMask(runtimeBytes, GetRelocations(state), state->relocationCount);

		uint8_t runtimeHash[32] = {};
		if (!HashSha256(runtimeBytes.data(), runtimeBytes.size(), runtimeHash))
			return false;

		return memcmp(runtimeHash, state->expectedHash, sizeof(runtimeHash)) == 0;
	}

	static bool Initialize(HMODULE hMod)
	{
		if (g_selfState != nullptr)
			return true;

		ProtectedModuleState* state = nullptr;
		if (!CreateModuleState(hMod, state) && !CreateRuntimeModuleState(hMod, state))
			return false;

		g_selfState = EncodePointer(state);
		return true;
	}

	static bool Verify()
	{
		if (!g_selfState)
			return true;

		auto* state = static_cast<ProtectedModuleState*>(DecodePointer(g_selfState));
		if (!VerifyModuleState(state))
		{
			SecurityFailure::Trigger("DLL integrity verification failed");
			return false;
		}

		return true;
	}
}
