#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#pragma comment(lib, "ws2_32.lib")
#include <cstdint>
#include <cstring>
#include "ChaCha20.h"
#include "RsaKeyExchange.h"
#include "Logger.h"
#include "XorStr.h"

namespace NetworkCrypto
{
	static constexpr uint8_t NonceC2S[12] = {
		0x54, 0x1E, 0xA9, 0x37, 0xC6, 0x82, 0x0B, 0xF4,
		0x6D, 0x25, 0x9A, 0x00
	};
	static constexpr uint8_t NonceS2C[12] = {
		0x54, 0x1E, 0xA9, 0x37, 0xC6, 0x82, 0x0B, 0xF4,
		0x6D, 0x25, 0x9A, 0x01
	};

	class ChaCha20Stream
	{
		uint8_t key[32];
		uint8_t nonce[12];
		uint64_t position = 0;
		uint32_t cachedBlockIdx = ~0u;
		uint8_t keystreamBlock[64]{};

		void ensureBlock(uint32_t blockIdx)
		{
			if (blockIdx == cachedBlockIdx) return;
			uint32_t state[16];
			state[0] = 0x61707865; state[1] = 0x3320646e;
			state[2] = 0x79622d32; state[3] = 0x6b206574;
			memcpy(&state[4], key, 32);
			state[12] = blockIdx;
			memcpy(&state[13], nonce, 12);
			uint32_t out[16];
			ChaCha20::Block(state, out);
			memcpy(keystreamBlock, out, 64);
			cachedBlockIdx = blockIdx;
		}

	public:
		void Init(const uint8_t* k, const uint8_t* n)
		{
			memcpy(key, k, 32);
			memcpy(nonce, n, 12);
			Reset();
		}

		void Reset()
		{
			position = 0;
			cachedBlockIdx = ~0u;
		}

		void Transform(uint8_t* data, size_t len)
		{
			for (size_t i = 0; i < len; i++)
			{
				uint32_t block = (uint32_t)(position / 64);
				uint32_t offset = (uint32_t)(position % 64);
				ensureBlock(block);
				data[i] ^= keystreamBlock[offset];
				position++;
			}
		}

		uint64_t GetPosition() const { return position; }
		void SetPosition(uint64_t pos) { position = pos; cachedBlockIdx = ~0u; }
	};

	typedef int (WSAAPI* PFN_send)(SOCKET, const char*, int, int);
	typedef int (WSAAPI* PFN_recv)(SOCKET, char*, int, int);

	static SOCKET g_lastSocket = INVALID_SOCKET;
	static uint32_t g_lastPeerAddr = 0;
	static uint16_t g_lastPeerPort = 0;
	static ChaCha20Stream g_sendStream;
	static ChaCha20Stream g_recvStream;
	static PFN_send g_originalSend = nullptr;
	static PFN_recv g_originalRecv = nullptr;

	static bool g_handshakeDone = false;
	static uint8_t g_sessionKey[32] = {};

	static uint8_t g_sendEncBuf[0x4000];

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
			g_sendStream.Reset();
			g_recvStream.Reset();
			g_handshakeDone = false;
			g_lastSocket = s;

			struct sockaddr_in peer = {};
			int peerLen = sizeof(peer);
			if (getpeername(s, (struct sockaddr*)&peer, &peerLen) == 0)
			{
				g_lastPeerAddr = peer.sin_addr.s_addr;
				g_lastPeerPort = peer.sin_port;
			}

			Logger::Log(XS("NetworkCrypto: New connection (socket=%x, port=%u), streams reset"),
				(uintptr_t)s, ntohs(g_lastPeerPort));
		}
	}

	static int WSAAPI HookedSend(SOCKET s, const char* buf, int len, int flags)
	{
		CheckConnection(s);

		if (!g_handshakeDone)
		{
			if (!RsaKeyExchange::GenerateSessionKey(g_sessionKey))
			{
				Logger::Error(XS("NetworkCrypto: Failed to generate session key"));
				return g_originalSend(s, buf, len, flags);
			}

			uint8_t ciphertext[256];
			size_t cipherLen = 0;
			if (!RsaKeyExchange::RsaEncrypt(g_sessionKey, 32, ciphertext, &cipherLen))
			{
				Logger::Error(XS("NetworkCrypto: Failed to RSA-encrypt session key"));
				return g_originalSend(s, buf, len, flags);
			}

			uint8_t handshake[260];
			memcpy(handshake, "KEYS", 4);
			memcpy(handshake + 4, ciphertext, 256);
			g_originalSend(s, (const char*)handshake, 260, 0);

			g_sendStream.Init(g_sessionKey, NonceC2S);
			g_recvStream.Init(g_sessionKey, NonceS2C);

			char ackBuf[8];
			int ackTotal = 0;
			while (ackTotal < 8)
			{
				fd_set readSet;
				FD_ZERO(&readSet);
				FD_SET(s, &readSet);
				timeval tv = { 5, 0 };

				int sel = select(0, &readSet, nullptr, nullptr, &tv);
				if (sel <= 0) ExitProcess(0);

				int r = g_originalRecv(s, ackBuf + ackTotal, 8 - ackTotal, 0);
				if (r > 0)
				{
					ackTotal += r;
				}
				else if (r == 0)
				{
					ExitProcess(0);
				}
				else
				{
					if (WSAGetLastError() == WSAEWOULDBLOCK)
						continue;
					ExitProcess(0);
				}
			}

			g_recvStream.Transform((uint8_t*)ackBuf, 8);
			if (memcmp(ackBuf, "KEYVALID", 8) != 0)
				ExitProcess(0);

			g_handshakeDone = true;

			Logger::Log(XS("NetworkCrypto: Handshake validated (socket=%x)"), (uintptr_t)s);
		}

		if (len > 0 && (size_t)len <= sizeof(g_sendEncBuf))
		{
			memcpy(g_sendEncBuf, buf, len);

			uint64_t savedPos = g_sendStream.GetPosition();
			g_sendStream.Transform(g_sendEncBuf, len);

			int result = g_originalSend(s, (const char*)g_sendEncBuf, len, flags);

			if (result <= 0)
				g_sendStream.SetPosition(savedPos);
			else if (result < len)
				g_sendStream.SetPosition(savedPos + result);

			return result;
		}

		return g_originalSend(s, buf, len, flags);
	}

	static int WSAAPI HookedRecv(SOCKET s, char* buf, int len, int flags)
	{
		int result = g_originalRecv(s, buf, len, flags);

		if (result > 0 && g_handshakeDone && s == g_lastSocket)
		{
			g_recvStream.Transform((uint8_t*)buf, result);
		}

		return result;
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
