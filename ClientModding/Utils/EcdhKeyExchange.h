#pragma once

#include <windows.h>
#include <bcrypt.h>
#include <cstdint>
#include <cstring>
#pragma comment(lib, "bcrypt.lib")

#include "Logger.h"
#include "XorStr.h"

namespace EcdhKeyExchange
{
	struct EcdhKeyPair {
		BCRYPT_KEY_HANDLE hKey;
		uint8_t pubXY[64];
	};

	static bool Generate(EcdhKeyPair& kp)
	{
		BCRYPT_ALG_HANDLE hAlg = NULL;
		kp.hKey = NULL;

		NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_ECDH_P256_ALGORITHM, NULL, 0);
		if (status != 0)
		{
			Logger::Error(XS("EcdhKeyExchange: BCryptOpenAlgorithmProvider failed (0x%08X)"), status);
			return false;
		}

		status = BCryptGenerateKeyPair(hAlg, &kp.hKey, 256, 0);
		if (status != 0)
		{
			Logger::Error(XS("EcdhKeyExchange: BCryptGenerateKeyPair failed (0x%08X)"), status);
			BCryptCloseAlgorithmProvider(hAlg, 0);
			return false;
		}

		status = BCryptFinalizeKeyPair(kp.hKey, 0);
		if (status != 0)
		{
			Logger::Error(XS("EcdhKeyExchange: BCryptFinalizeKeyPair failed (0x%08X)"), status);
			BCryptDestroyKey(kp.hKey);
			kp.hKey = NULL;
			BCryptCloseAlgorithmProvider(hAlg, 0);
			return false;
		}

		uint8_t blob[8 + 64];
		ULONG blobLen = 0;
		status = BCryptExportKey(kp.hKey, NULL, BCRYPT_ECCPUBLIC_BLOB, blob, sizeof(blob), &blobLen, 0);
		if (status != 0 || blobLen < 8 + 64)
		{
			Logger::Error(XS("EcdhKeyExchange: BCryptExportKey failed (0x%08X, len=%u)"), status, blobLen);
			BCryptDestroyKey(kp.hKey);
			kp.hKey = NULL;
			BCryptCloseAlgorithmProvider(hAlg, 0);
			return false;
		}

		memcpy(kp.pubXY, blob + 8, 64);

		BCryptCloseAlgorithmProvider(hAlg, 0);
		return true;
	}

	static bool ComputeSharedSecret(const EcdhKeyPair& myKey,
		const uint8_t peerPubXY[64],
		uint8_t sharedOut[32])
	{
		BCRYPT_ALG_HANDLE hAlg = NULL;
		BCRYPT_KEY_HANDLE hPeerKey = NULL;
		BCRYPT_SECRET_HANDLE hSecret = NULL;
		bool success = false;

		NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_ECDH_P256_ALGORITHM, NULL, 0);
		if (status != 0)
		{
			Logger::Error(XS("EcdhKeyExchange: BCryptOpenAlgorithmProvider (peer) failed (0x%08X)"), status);
			return false;
		}

		uint8_t peerBlob[8 + 64];
		BCRYPT_ECCKEY_BLOB* peerHeader = (BCRYPT_ECCKEY_BLOB*)peerBlob;
		peerHeader->dwMagic = BCRYPT_ECDH_PUBLIC_P256_MAGIC;
		peerHeader->cbKey = 32;
		memcpy(peerBlob + 8, peerPubXY, 64);

		status = BCryptImportKeyPair(hAlg, NULL, BCRYPT_ECCPUBLIC_BLOB, &hPeerKey, peerBlob, sizeof(peerBlob), 0);
		if (status != 0)
		{
			Logger::Error(XS("EcdhKeyExchange: BCryptImportKeyPair (peer) failed (0x%08X)"), status);
			BCryptCloseAlgorithmProvider(hAlg, 0);
			return false;
		}

		status = BCryptSecretAgreement(myKey.hKey, hPeerKey, &hSecret, 0);
		if (status != 0)
		{
			Logger::Error(XS("EcdhKeyExchange: BCryptSecretAgreement failed (0x%08X)"), status);
			BCryptDestroyKey(hPeerKey);
			BCryptCloseAlgorithmProvider(hAlg, 0);
			return false;
		}

		BCryptBuffer kdfParam = {};
		kdfParam.cbBuffer = sizeof(BCRYPT_SHA256_ALGORITHM);
		kdfParam.BufferType = KDF_HASH_ALGORITHM;
		kdfParam.pvBuffer = (PVOID)BCRYPT_SHA256_ALGORITHM;

		BCryptBufferDesc kdfParamDesc = {};
		kdfParamDesc.ulVersion = BCRYPTBUFFER_VERSION;
		kdfParamDesc.cBuffers = 1;
		kdfParamDesc.pBuffers = &kdfParam;

		ULONG resultLen = 0;
		status = BCryptDeriveKey(hSecret, BCRYPT_KDF_HASH, &kdfParamDesc, sharedOut, 32, &resultLen, 0);
		if (status != 0 || resultLen != 32)
		{
			Logger::Error(XS("EcdhKeyExchange: BCryptDeriveKey failed (0x%08X, len=%u)"), status, resultLen);
			BCryptDestroySecret(hSecret);
			BCryptDestroyKey(hPeerKey);
			BCryptCloseAlgorithmProvider(hAlg, 0);
			return false;
		}

		success = true;

		BCryptDestroySecret(hSecret);
		BCryptDestroyKey(hPeerKey);
		BCryptCloseAlgorithmProvider(hAlg, 0);
		return success;
	}

	static void Destroy(EcdhKeyPair& kp)
	{
		if (kp.hKey)
		{
			BCryptDestroyKey(kp.hKey);
			kp.hKey = NULL;
		}
		SecureZeroMemory(kp.pubXY, sizeof(kp.pubXY));
	}
}
