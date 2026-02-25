#pragma once

#include <windows.h>
#include <bcrypt.h>
#include <cstdint>
#include <cstring>
#pragma comment(lib, "bcrypt.lib")

namespace HkdfSha256
{
	static bool HmacSha256(const uint8_t* key, size_t keyLen,
		const uint8_t* data, size_t dataLen,
		uint8_t out[32])
	{
		BCRYPT_ALG_HANDLE hAlg = NULL;
		BCRYPT_HASH_HANDLE hHash = NULL;
		bool success = false;

		NTSTATUS status = BCryptOpenAlgorithmProvider(
			&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG);
		if (status != 0) return false;

		ULONG hashObjSize = 0;
		ULONG resultLen = 0;
		status = BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH,
			(PUCHAR)&hashObjSize, sizeof(hashObjSize), &resultLen, 0);
		if (status != 0)
		{
			BCryptCloseAlgorithmProvider(hAlg, 0);
			return false;
		}

		uint8_t* hashObj = new uint8_t[hashObjSize];

		status = BCryptCreateHash(hAlg, &hHash, hashObj, hashObjSize,
			(PUCHAR)key, (ULONG)keyLen, 0);
		if (status != 0)
		{
			delete[] hashObj;
			BCryptCloseAlgorithmProvider(hAlg, 0);
			return false;
		}

		status = BCryptHashData(hHash, (PUCHAR)data, (ULONG)dataLen, 0);
		if (status == 0)
		{
			status = BCryptFinishHash(hHash, out, 32, 0);
			if (status == 0) success = true;
		}

		BCryptDestroyHash(hHash);
		delete[] hashObj;
		BCryptCloseAlgorithmProvider(hAlg, 0);
		return success;
	}

	static bool DeriveKey(const uint8_t* ikm, size_t ikmLen,
		const uint8_t* salt, size_t saltLen,
		const uint8_t* info, size_t infoLen,
		uint8_t okm[32])
	{
		uint8_t prk[32];
		const uint8_t defaultSalt[32] = {};

		const uint8_t* useSalt = (salt && saltLen > 0) ? salt : defaultSalt;
		size_t useSaltLen = (salt && saltLen > 0) ? saltLen : 32;

		if (!HmacSha256(useSalt, useSaltLen, ikm, ikmLen, prk))
			return false;

		uint8_t expandInput[256 + 1];
		if (infoLen > 255) return false;

		if (info && infoLen > 0)
			memcpy(expandInput, info, infoLen);
		expandInput[infoLen] = 0x01;

		if (!HmacSha256(prk, 32, expandInput, infoLen + 1, okm))
		{
			SecureZeroMemory(prk, 32);
			return false;
		}

		SecureZeroMemory(prk, 32);
		return true;
	}
}
