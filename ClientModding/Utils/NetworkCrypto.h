#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#pragma comment(lib, "ws2_32.lib")
#include <cstdint>
#include <cstring>
#include "ChaCha20.h"
#include "Poly1305.h"
#include "RsaKeyExchange.h"
#include "EcdhKeyExchange.h"
#include "HkdfSha256.h"
#include "Logger.h"
#include "XorStr.h"

namespace NetworkCrypto
{
	static void BuildNonce(uint8_t direction, uint64_t counter, uint8_t nonce[12])
	{
		nonce[0] = direction;
		nonce[1] = 0; nonce[2] = 0; nonce[3] = 0;
		nonce[4] = (uint8_t)(counter >> 56);
		nonce[5] = (uint8_t)(counter >> 48);
		nonce[6] = (uint8_t)(counter >> 40);
		nonce[7] = (uint8_t)(counter >> 32);
		nonce[8] = (uint8_t)(counter >> 24);
		nonce[9] = (uint8_t)(counter >> 16);
		nonce[10] = (uint8_t)(counter >> 8);
		nonce[11] = (uint8_t)(counter);
	}

	static size_t Pad16(size_t len) { return (16 - (len & 15)) & 15; }

	static void WriteLe64(uint8_t* dst, uint64_t v)
	{
		dst[0] = (uint8_t)v; dst[1] = (uint8_t)(v >> 8);
		dst[2] = (uint8_t)(v >> 16); dst[3] = (uint8_t)(v >> 24);
		dst[4] = (uint8_t)(v >> 32); dst[5] = (uint8_t)(v >> 40);
		dst[6] = (uint8_t)(v >> 48); dst[7] = (uint8_t)(v >> 56);
	}

	static void AeadEncrypt(const uint8_t key[32], uint8_t direction, uint64_t& counter,
		const uint8_t* plain, size_t plainLen,
		uint8_t* frameOut, size_t* frameOutLen)
	{
		uint8_t nonce[12];
		BuildNonce(direction, counter, nonce);
		counter++;

		uint8_t polyKey[32] = {};
		ChaCha20::Transform(key, nonce, 0, polyKey, 32);

		uint8_t* ct = frameOut + 2;
		memcpy(ct, plain, plainLen);
		ChaCha20::Transform(key, nonce, 1, ct, plainLen);

		size_t padLen = Pad16(plainLen);
		size_t macDataLen = plainLen + padLen + 8 + 8;
		uint8_t macData[0x10000 + 32];
		memcpy(macData, ct, plainLen);
		memset(macData + plainLen, 0, padLen);
		WriteLe64(macData + plainLen + padLen, 0);
		WriteLe64(macData + plainLen + padLen + 8, plainLen);

		uint8_t* tag = ct + plainLen;
		Poly1305::ComputeTag(polyKey, macData, macDataLen, tag);

		uint16_t wireLen = (uint16_t)(plainLen + 16);
		frameOut[0] = (uint8_t)(wireLen >> 8);
		frameOut[1] = (uint8_t)(wireLen);

		*frameOutLen = 2 + plainLen + 16;
	}

	static bool AeadDecrypt(const uint8_t key[32], uint8_t direction, uint64_t& counter,
		const uint8_t* frame, size_t frameLen,
		uint8_t* plainOut, size_t* plainOutLen, size_t* bytesConsumed)
	{
		*plainOutLen = 0;
		*bytesConsumed = 0;

		if (frameLen < 2) return true;

		uint16_t wireLen = ((uint16_t)frame[0] << 8) | frame[1];
		if (wireLen < 16) return false;

		size_t totalFrame = 2 + (size_t)wireLen;
		if (frameLen < totalFrame) return true;

		size_t ctLen = wireLen - 16;
		const uint8_t* ct = frame + 2;
		const uint8_t* tagIn = ct + ctLen;

		uint8_t nonce[12];
		BuildNonce(direction, counter, nonce);

		uint8_t polyKey[32] = {};
		ChaCha20::Transform(key, nonce, 0, polyKey, 32);

		size_t padLen = Pad16(ctLen);
		size_t macDataLen = ctLen + padLen + 8 + 8;
		uint8_t macData[0x10000 + 32];
		memcpy(macData, ct, ctLen);
		memset(macData + ctLen, 0, padLen);
		WriteLe64(macData + ctLen + padLen, 0);
		WriteLe64(macData + ctLen + padLen + 8, ctLen);

		uint8_t expectedTag[16];
		Poly1305::ComputeTag(polyKey, macData, macDataLen, expectedTag);

		uint8_t diff = 0;
		for (int i = 0; i < 16; i++) diff |= tagIn[i] ^ expectedTag[i];
		if (diff != 0) return false;

		memcpy(plainOut, ct, ctLen);
		ChaCha20::Transform(key, nonce, 1, plainOut, ctLen);

		counter++;
		*plainOutLen = ctLen;
		*bytesConsumed = totalFrame;
		return true;
	}

	typedef int (WSAAPI* PFN_send)(SOCKET, const char*, int, int);
	typedef int (WSAAPI* PFN_recv)(SOCKET, char*, int, int);

	static SOCKET g_lastSocket = INVALID_SOCKET;
	static uint32_t g_lastPeerAddr = 0;
	static uint16_t g_lastPeerPort = 0;
	static PFN_send g_originalSend = nullptr;
	static PFN_recv g_originalRecv = nullptr;

	static bool g_handshakeDone = false;
	static bool g_firstRecvAfterHandshake = false;
	static uint8_t g_sessionKey[32] = {};

	static uint64_t g_sendCounter = 0;
	static uint64_t g_recvCounter = 0;

	static uint8_t g_recvRawBuf[0x10000];
	static int g_recvRawLen = 0;

	static uint8_t g_recvPlainBuf[0x10000];
	static int g_recvPlainLen = 0;
	static int g_recvPlainOff = 0;

	static uint8_t g_sendFrameBuf[0x10000 + 18];

	static void CheckConnection(SOCKET s)
	{
		bool needsReset = false;

		if (s != g_lastSocket)
		{
			needsReset = true;
		}
		else
		{
			struct sockaddr_in peer = {};
			int peerLen = sizeof(peer);
			if (getpeername(s, (struct sockaddr*)&peer, &peerLen) == 0)
			{
				if (peer.sin_addr.s_addr != g_lastPeerAddr || peer.sin_port != g_lastPeerPort)
					needsReset = true;
			}
		}

		if (needsReset)
		{
			g_handshakeDone = false;
			g_firstRecvAfterHandshake = false;
			g_sendCounter = 0;
			g_recvCounter = 0;
			g_recvRawLen = 0;
			g_recvPlainLen = 0;
			g_recvPlainOff = 0;
			g_lastSocket = s;

			struct sockaddr_in peer = {};
			int peerLen = sizeof(peer);
			if (getpeername(s, (struct sockaddr*)&peer, &peerLen) == 0)
			{
				g_lastPeerAddr = peer.sin_addr.s_addr;
				g_lastPeerPort = peer.sin_port;
			}

			Logger::Log(XS("NetworkCrypto: New connection (socket=%x, port=%u), AEAD reset"),
				(uintptr_t)s, ntohs(g_lastPeerPort));
		}
	}

	static bool SendAll(SOCKET s, const uint8_t* data, int len)
	{
		int sent = 0;
		while (sent < len)
		{
			int r = g_originalSend(s, (const char*)(data + sent), len - sent, 0);
			if (r <= 0) return false;
			sent += r;
		}
		return true;
	}

	static bool RecvExact(SOCKET s, uint8_t* buf, int needed)
	{
		int total = 0;
		while (total < needed)
		{
			fd_set readSet;
			FD_ZERO(&readSet);
			FD_SET(s, &readSet);
			timeval tv = { 5, 0 };

			int sel = select(0, &readSet, nullptr, nullptr, &tv);
			if (sel <= 0) return false;

			int r = g_originalRecv(s, (char*)(buf + total), needed - total, 0);
			if (r > 0)
				total += r;
			else if (r == 0)
				return false;
			else
			{
				if (WSAGetLastError() == WSAEWOULDBLOCK)
					continue;
				return false;
			}
		}
		return true;
	}

	static int WSAAPI HookedSend(SOCKET s, const char* buf, int len, int flags)
	{
		CheckConnection(s);

		if (!g_handshakeDone)
		{
			uint8_t serverHello[96];
			if (!RecvExact(s, serverHello, 96))
			{
				Logger::Error(XS("NetworkCrypto: Failed to receive server hello"));
				return g_originalSend(s, buf, len, flags);
			}

			uint8_t serverChallenge[32];
			uint8_t serverEcdhPub[64];
			memcpy(serverChallenge, serverHello, 32);
			memcpy(serverEcdhPub, serverHello + 32, 64);

			uint8_t clientRandom[32];
			if (!RsaKeyExchange::GenerateSessionKey(clientRandom))
			{
				Logger::Error(XS("NetworkCrypto: Failed to generate client random"));
				SecureZeroMemory(serverHello, 96);
				return g_originalSend(s, buf, len, flags);
			}

			EcdhKeyExchange::EcdhKeyPair myEcdh = {};
			if (!EcdhKeyExchange::Generate(myEcdh))
			{
				Logger::Error(XS("NetworkCrypto: Failed to generate ECDH key pair"));
				SecureZeroMemory(clientRandom, 32);
				SecureZeroMemory(serverHello, 96);
				return g_originalSend(s, buf, len, flags);
			}

			uint8_t payload[128];
			memcpy(payload, clientRandom, 32);
			memcpy(payload + 32, serverChallenge, 32);
			memcpy(payload + 64, myEcdh.pubXY, 64);

			uint8_t ciphertext[256];
			size_t cipherLen = 0;
			if (!RsaKeyExchange::RsaEncrypt(payload, 128, ciphertext, &cipherLen))
			{
				Logger::Error(XS("NetworkCrypto: Failed to RSA-encrypt handshake payload"));
				EcdhKeyExchange::Destroy(myEcdh);
				SecureZeroMemory(clientRandom, 32);
				SecureZeroMemory(payload, 128);
				SecureZeroMemory(serverHello, 96);
				return g_originalSend(s, buf, len, flags);
			}

			uint8_t handshake[260];
			memcpy(handshake, "KEYS", 4);
			memcpy(handshake + 4, ciphertext, 256);
			g_originalSend(s, (const char*)handshake, 260, 0);

			uint8_t ecdhShared[32];
			if (!EcdhKeyExchange::ComputeSharedSecret(myEcdh, serverEcdhPub, ecdhShared))
			{
				Logger::Error(XS("NetworkCrypto: ECDH shared secret computation failed"));
				EcdhKeyExchange::Destroy(myEcdh);
				SecureZeroMemory(clientRandom, 32);
				SecureZeroMemory(payload, 128);
				SecureZeroMemory(serverHello, 96);
				ExitProcess(0);
			}

			EcdhKeyExchange::Destroy(myEcdh);

			uint8_t ikm[96];
			memcpy(ikm, ecdhShared, 32);
			memcpy(ikm + 32, clientRandom, 32);
			memcpy(ikm + 64, serverChallenge, 32);

			if (!HkdfSha256::DeriveKey(
				ikm, 96,
				(const uint8_t*)"NostaleAEAD-v2", 14,
				(const uint8_t*)"session-key", 11,
				g_sessionKey))
			{
				Logger::Error(XS("NetworkCrypto: HKDF key derivation failed"));
				SecureZeroMemory(ecdhShared, 32);
				SecureZeroMemory(ikm, 96);
				SecureZeroMemory(clientRandom, 32);
				SecureZeroMemory(payload, 128);
				SecureZeroMemory(serverHello, 96);
				ExitProcess(0);
			}

			SecureZeroMemory(ecdhShared, 32);
			SecureZeroMemory(ikm, 96);
			SecureZeroMemory(clientRandom, 32);
			SecureZeroMemory(payload, 128);
			SecureZeroMemory(serverHello, 96);
			SecureZeroMemory(serverChallenge, 32);
			SecureZeroMemory(serverEcdhPub, 64);

			uint8_t ackFrame[26];
			if (!RecvExact(s, ackFrame, 26))
				ExitProcess(0);

			uint8_t ackPlain[8];
			size_t ackPlainLen = 0, ackConsumed = 0;
			if (!AeadDecrypt(g_sessionKey, 0x01, g_recvCounter, ackFrame, 26, ackPlain, &ackPlainLen, &ackConsumed))
				ExitProcess(0);

			if (ackPlainLen != 8 || memcmp(ackPlain, "KEYVALID", 8) != 0)
				ExitProcess(0);

			g_handshakeDone = true;
			g_firstRecvAfterHandshake = true;
			Logger::Log(XS("NetworkCrypto: AEAD handshake validated with ECDHE (socket=%x)"), (uintptr_t)s);
		}

		if (len > 0 && (size_t)len <= 0xFFFF - 16)
		{
			size_t frameLen = 0;
			AeadEncrypt(g_sessionKey, 0x00, g_sendCounter,
				(const uint8_t*)buf, (size_t)len,
				g_sendFrameBuf, &frameLen);

			if (!SendAll(s, g_sendFrameBuf, (int)frameLen))
				return SOCKET_ERROR;

			return len;
		}

		return g_originalSend(s, buf, len, flags);
	}

	static int WSAAPI HookedRecv(SOCKET s, char* buf, int len, int flags)
	{
		if (!g_handshakeDone || s != g_lastSocket)
			return g_originalRecv(s, buf, len, flags);

		if (g_recvPlainOff < g_recvPlainLen)
		{
			int avail = g_recvPlainLen - g_recvPlainOff;
			int toCopy = (avail < len) ? avail : len;
			memcpy(buf, g_recvPlainBuf + g_recvPlainOff, toCopy);
			g_recvPlainOff += toCopy;
			if (g_recvPlainOff >= g_recvPlainLen)
			{
				g_recvPlainOff = 0;
				g_recvPlainLen = 0;
			}
			return toCopy;
		}

		g_recvPlainLen = 0;
		g_recvPlainOff = 0;

		while (true)
		{
			int processed = 0;
			while (processed < g_recvRawLen)
			{
				uint8_t plainTmp[0x10000];
				size_t plainLen = 0, consumed = 0;

				bool ok = AeadDecrypt(g_sessionKey, 0x01, g_recvCounter,
					g_recvRawBuf + processed, g_recvRawLen - processed,
					plainTmp, &plainLen, &consumed);

				if (!ok)
				{
					Logger::Error(XS("NetworkCrypto: AEAD authentication failure — disconnecting"));
					ExitProcess(0);
				}

				if (consumed == 0) break;

				if (g_recvPlainLen + (int)plainLen <= (int)sizeof(g_recvPlainBuf))
				{
					memcpy(g_recvPlainBuf + g_recvPlainLen, plainTmp, plainLen);
					g_recvPlainLen += (int)plainLen;
				}
				processed += (int)consumed;
			}

			if (processed > 0)
			{
				g_recvRawLen -= processed;
				if (g_recvRawLen > 0)
					memmove(g_recvRawBuf, g_recvRawBuf + processed, g_recvRawLen);
			}

			if (g_recvPlainLen > 0)
			{
				int toCopy = (g_recvPlainLen < len) ? g_recvPlainLen : len;
				memcpy(buf, g_recvPlainBuf, toCopy);
				g_recvPlainOff = toCopy;
				if (g_recvPlainOff >= g_recvPlainLen)
				{
					g_recvPlainOff = 0;
					g_recvPlainLen = 0;
				}
				return toCopy;
			}

			int space = (int)sizeof(g_recvRawBuf) - g_recvRawLen;
			if (space <= 0)
				ExitProcess(0);

			int recvd = g_originalRecv(s, (char*)(g_recvRawBuf + g_recvRawLen), space, flags);
			if (recvd <= 0)
			{
				if (g_firstRecvAfterHandshake && WSAGetLastError() == WSAEWOULDBLOCK)
				{
					fd_set readSet;
					FD_ZERO(&readSet);
					FD_SET(s, &readSet);
					timeval tv = { 5, 0 };

					int sel = select(0, &readSet, nullptr, nullptr, &tv);
					if (sel > 0)
					{
						recvd = g_originalRecv(s, (char*)(g_recvRawBuf + g_recvRawLen), space, 0);
						if (recvd > 0)
						{
							g_firstRecvAfterHandshake = false;
							g_recvRawLen += recvd;
							continue;
						}
					}

					g_firstRecvAfterHandshake = false;
				}

				return recvd;
			}

			g_firstRecvAfterHandshake = false;
			g_recvRawLen += recvd;
		}
	}

	static uintptr_t ReadThunkTarget(uintptr_t thunkAddr)
	{
		uint8_t* p = (uint8_t*)thunkAddr;
		if (p[0] == 0xFF && p[1] == 0x25)
		{
			uintptr_t* iatSlot = (uintptr_t*)(*(uint32_t*)(p + 2));
			return *iatSlot;
		}
		return 0;
	}

	static bool PatchCall(uintptr_t callAddr, void* newTarget)
	{
		if (*(uint8_t*)callAddr != 0xE8) return false;

		DWORD oldProtect;
		VirtualProtect((void*)(callAddr + 1), 4, PAGE_EXECUTE_READWRITE, &oldProtect);
		*(int32_t*)(callAddr + 1) = (int32_t)((uintptr_t)newTarget - (callAddr + 5));
		VirtualProtect((void*)(callAddr + 1), 4, oldProtect, &oldProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)callAddr, 5);
		return true;
	}

	static uintptr_t PatchCallsInFunction(uintptr_t funcAddr, int searchLen, void* newTarget, uintptr_t expectedTarget)
	{
		uintptr_t originalFunc = 0;
		uint8_t* p = (uint8_t*)funcAddr;
		int patchCount = 0;

		for (int i = 0; i < searchLen - 5; i++)
		{
			if (p[i] != 0xE8) continue;

			int32_t relOffset = *(int32_t*)(p + i + 1);
			uintptr_t callTarget = (uintptr_t)(p + i + 5) + relOffset;

			uint8_t* t = (uint8_t*)callTarget;
			if (t[0] != 0xFF || t[1] != 0x25) continue;

			uintptr_t thunkTarget = ReadThunkTarget(callTarget);

			if (thunkTarget != expectedTarget)
			{
				Logger::Log(XS("NetworkCrypto: Skipping thunk at %x (resolves to %x, want %x)"),
					callTarget, thunkTarget, expectedTarget);
				continue;
			}

			originalFunc = thunkTarget;
			PatchCall((uintptr_t)(p + i), newTarget);
			patchCount++;
		}

		Logger::Log(XS("NetworkCrypto: Patched %d CALL(s) in func %x (searchLen=%x)"),
			patchCount, funcAddr, searchLen);
		return originalFunc;
	}

	static bool Initialize(uintptr_t sendWrapperAddr, uintptr_t recvWrapperAddr)
	{
		uintptr_t realSend = 0, realRecv = 0;
		HMODULE hWsock = GetModuleHandleA("wsock32.dll");
		HMODULE hWs2   = GetModuleHandleA("ws2_32.dll");

		if (hWsock)
		{
			realSend = (uintptr_t)GetProcAddress(hWsock, "send");
			realRecv = (uintptr_t)GetProcAddress(hWsock, "recv");
		}
		if (!realSend && hWs2) realSend = (uintptr_t)GetProcAddress(hWs2, "send");
		if (!realRecv && hWs2) realRecv = (uintptr_t)GetProcAddress(hWs2, "recv");

		if (!realSend || !realRecv)
		{
			Logger::Error(XS("NetworkCrypto: Cannot resolve send/recv via GetProcAddress (send=%x, recv=%x)"),
				realSend, realRecv);
			return false;
		}

		Logger::Log(XS("NetworkCrypto: Real send=%x, recv=%x"), realSend, realRecv);

		g_originalSend = (PFN_send)PatchCallsInFunction(sendWrapperAddr, 0xA8, (void*)HookedSend, realSend);
		g_originalRecv = (PFN_recv)PatchCallsInFunction(recvWrapperAddr, 0x46, (void*)HookedRecv, realRecv);

		if (!g_originalSend || !g_originalRecv)
		{
			Logger::Error(XS("NetworkCrypto: Failed to find send/recv CALL in wrappers (origSend=%x, origRecv=%x)"),
				(uintptr_t)g_originalSend, (uintptr_t)g_originalRecv);
			return false;
		}

		Logger::Success(XS("NetworkCrypto: Hooked send/recv (orig send=%x, recv=%x)"),
			(uintptr_t)g_originalSend, (uintptr_t)g_originalRecv);
		return true;
	}
}
