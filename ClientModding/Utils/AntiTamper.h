#pragma once

#include <windows.h>
#include <TlHelp32.h>
#include <cstdint>
#include <cstring>
#include "XorStr.h"
#include "IntegrityCheck.h"

namespace AntiTamper
{
	typedef LONG(NTAPI* PFN_NtQueryInformationProcess)(HANDLE, ULONG, PVOID, ULONG, PULONG);
	typedef LONG(NTAPI* PFN_NtSetInformationThread)(HANDLE, ULONG, PVOID, ULONG);

	static PFN_NtQueryInformationProcess pNtQueryInformationProcess = nullptr;
	static PFN_NtSetInformationThread pNtSetInformationThread = nullptr;

	static volatile bool g_running = false;
	static HANDLE g_watchdogThread = nullptr;

	static constexpr size_t MAX_MODULES = 256;
	static uintptr_t g_moduleBaseline[MAX_MODULES] = {};
	static size_t g_moduleCount = 0;
	static wchar_t g_systemDir[MAX_PATH] = {};
	static size_t g_systemDirLen = 0;

	static uintptr_t g_gameTextBase = 0;
	static size_t g_gameTextSize = 0;
	static uint32_t g_gameBaseline = 0;

	static bool ResolveNtdll()
	{
		HMODULE hNtdll = GetModuleHandleA(XS("ntdll.dll"));
		if (!hNtdll) return false;

		pNtQueryInformationProcess = (PFN_NtQueryInformationProcess)
			GetProcAddress(hNtdll, XS("NtQueryInformationProcess"));
		pNtSetInformationThread = (PFN_NtSetInformationThread)
			GetProcAddress(hNtdll, XS("NtSetInformationThread"));

		return pNtQueryInformationProcess && pNtSetInformationThread;
	}

	static void CheckPEB()
	{
		BOOL beingDebugged = FALSE;
		__asm
		{
			mov eax, fs:[0x30]
			movzx eax, byte ptr [eax + 0x2]
			mov beingDebugged, eax
		}
		if (beingDebugged)
			ExitProcess(0);
	}

	static void CheckDebugPort()
	{
		DWORD debugPort = 0;
		LONG status = pNtQueryInformationProcess(
			GetCurrentProcess(), 0x7, &debugPort, sizeof(debugPort), nullptr);
		if (status == 0 && debugPort != 0)
			ExitProcess(0);
	}

	static void CheckDebugObjectHandle()
	{
		HANDLE debugObject = nullptr;
		LONG status = pNtQueryInformationProcess(
			GetCurrentProcess(), 0x1E, &debugObject, sizeof(debugObject), nullptr);
		if (status == 0)
			ExitProcess(0);
	}

	static void CheckHardwareBreakpoints()
	{
		DWORD pid = GetCurrentProcessId();
		DWORD tid = GetCurrentThreadId();
		HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
		if (snap == INVALID_HANDLE_VALUE) return;

		THREADENTRY32 te = {};
		te.dwSize = sizeof(te);

		if (Thread32First(snap, &te))
		{
			do
			{
				if (te.th32OwnerProcessID != pid) continue;
				if (te.th32ThreadID == tid) continue;

				HANDLE hThread = OpenThread(
					THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME,
					FALSE, te.th32ThreadID);
				if (!hThread) continue;

				SuspendThread(hThread);
				CONTEXT ctx = {};
				ctx.ContextFlags = CONTEXT_DEBUG_REGISTERS;
				if (GetThreadContext(hThread, &ctx))
				{
					if (ctx.Dr0 || ctx.Dr1 || ctx.Dr2 || ctx.Dr3)
					{
						ResumeThread(hThread);
						CloseHandle(hThread);
						CloseHandle(snap);
						ExitProcess(0);
					}
				}
				ResumeThread(hThread);
				CloseHandle(hThread);
			} while (Thread32Next(snap, &te));
		}

		CloseHandle(snap);
	}

	static void CaptureModuleSnapshot()
	{
		g_moduleCount = 0;
		GetSystemDirectoryW(g_systemDir, MAX_PATH);
		g_systemDirLen = wcslen(g_systemDir);

		HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
		if (snap == INVALID_HANDLE_VALUE) return;

		MODULEENTRY32W me = {};
		me.dwSize = sizeof(me);

		if (Module32FirstW(snap, &me))
		{
			do
			{
				if (g_moduleCount < MAX_MODULES)
					g_moduleBaseline[g_moduleCount++] = (uintptr_t)me.modBaseAddr;
			} while (Module32NextW(snap, &me) && g_moduleCount < MAX_MODULES);
		}

		CloseHandle(snap);
	}

	static void CheckModules()
	{
		HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
		if (snap == INVALID_HANDLE_VALUE) return;

		MODULEENTRY32W me = {};
		me.dwSize = sizeof(me);

		if (Module32FirstW(snap, &me))
		{
			do
			{
				uintptr_t base = (uintptr_t)me.modBaseAddr;
				bool known = false;
				for (size_t i = 0; i < g_moduleCount; ++i)
				{
					if (g_moduleBaseline[i] == base)
					{
						known = true;
						break;
					}
				}

				if (!known)
				{
					if (_wcsnicmp(me.szExePath, g_systemDir, g_systemDirLen) != 0)
					{
						CloseHandle(snap);
						ExitProcess(0);
					}
					if (g_moduleCount < MAX_MODULES)
						g_moduleBaseline[g_moduleCount++] = base;
				}
			} while (Module32NextW(snap, &me));
		}

		CloseHandle(snap);
	}

	static bool CaptureGameBaseline()
	{
		HMODULE hGame = GetModuleHandle(NULL);
		if (!hGame) return false;

		auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(hGame);
		if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;

		auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(
			reinterpret_cast<uint8_t*>(hGame) + dos->e_lfanew);
		if (nt->Signature != IMAGE_NT_SIGNATURE) return false;

		auto* section = IMAGE_FIRST_SECTION(nt);
		for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i)
		{
			if (memcmp(section[i].Name, ".text", 5) == 0)
			{
				g_gameTextBase = reinterpret_cast<uintptr_t>(hGame)
					+ section[i].VirtualAddress;
				g_gameTextSize = section[i].Misc.VirtualSize;
				g_gameBaseline = IntegrityCheck::HashFNV1a(
					reinterpret_cast<const uint8_t*>(g_gameTextBase),
					g_gameTextSize);
				return true;
			}
		}
		return false;
	}

	static void VerifyGameText()
	{
		if (!g_gameTextBase || !g_gameTextSize) return;

		uint32_t current = IntegrityCheck::HashFNV1a(
			reinterpret_cast<const uint8_t*>(g_gameTextBase), g_gameTextSize);
		if (current != g_gameBaseline)
			ExitProcess(0);
	}

	static DWORD WINAPI WatchdogProc(LPVOID)
	{
		if (pNtSetInformationThread)
			pNtSetInformationThread(GetCurrentThread(), 0x11, nullptr, 0);

		while (g_running)
		{
			CheckPEB();
			CheckDebugPort();
			CheckDebugObjectHandle();
			CheckHardwareBreakpoints();
			CheckModules();
			VerifyGameText();
			IntegrityCheck::Verify();

			Sleep(500);
		}
		return 0;
	}

	static bool Initialize()
	{
		if (!ResolveNtdll()) return false;
		CaptureGameBaseline();
		CaptureModuleSnapshot();
		return true;
	}

	static void StartWatchdog()
	{
		g_running = true;
		g_watchdogThread = CreateThread(
			nullptr, 0, WatchdogProc, nullptr, 0, nullptr);
	}

	static void StopWatchdog()
	{
		g_running = false;
		if (g_watchdogThread)
		{
			WaitForSingleObject(g_watchdogThread, 2000);
			CloseHandle(g_watchdogThread);
			g_watchdogThread = nullptr;
		}
	}
}
