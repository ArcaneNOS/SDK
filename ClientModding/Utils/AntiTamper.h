#pragma once

#include <windows.h>
#include <TlHelp32.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include "XorStr.h"
#include "IntegrityCheck.h"
#include "SecurityFailure.h"

namespace AntiTamper
{
	typedef LONG(NTAPI* PFN_NtQueryInformationProcess)(HANDLE, ULONG, PVOID, ULONG, PULONG);
	typedef LONG(NTAPI* PFN_NtSetInformationThread)(HANDLE, ULONG, PVOID, ULONG);

	static PFN_NtQueryInformationProcess pNtQueryInformationProcess = nullptr;
	static PFN_NtSetInformationThread pNtSetInformationThread = nullptr;

	static std::atomic<bool> g_running{ false };
	static HANDLE g_watchdogThread = nullptr;

	static constexpr size_t MAX_MODULES = 256;
	static uintptr_t g_moduleBaseline[MAX_MODULES] = {};
	static size_t g_moduleCount = 0;
	static wchar_t g_systemDir[MAX_PATH] = {};
	static size_t g_systemDirLen = 0;

	static void* g_gameState = nullptr;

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

	static bool IsSystemModulePath(const wchar_t* modulePath)
	{
		if (!modulePath || modulePath[0] == L'\0')
			return false;

		if (_wcsnicmp(modulePath, g_systemDir, g_systemDirLen) != 0)
			return false;

		wchar_t next = modulePath[g_systemDirLen];
		return next == L'\\' || next == L'/' || next == L'\0';
	}

	static bool HasBackedModulePath(const wchar_t* modulePath)
	{
		if (!modulePath || modulePath[0] == L'\0')
			return false;

		DWORD attributes = GetFileAttributesW(modulePath);
		return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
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
			SecurityFailure::Trigger("PEB BeingDebugged flag set");
	}

	static void CheckDebugPort()
	{
		ULONG_PTR debugPort = 0;
		LONG status = pNtQueryInformationProcess(
			GetCurrentProcess(), 0x7, &debugPort, sizeof(debugPort), nullptr);
		if (status == 0 && debugPort != 0)
			SecurityFailure::Trigger("Process debug port detected");
	}

	static void CheckDebugObjectHandle()
	{
		HANDLE debugObject = nullptr;
		LONG status = pNtQueryInformationProcess(
			GetCurrentProcess(), 0x1E, &debugObject, sizeof(debugObject), nullptr);
		if (status == 0 && debugObject != nullptr)
		{
			CloseHandle(debugObject);
			SecurityFailure::Trigger("Process debug object detected");
		}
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

				if (SuspendThread(hThread) == static_cast<DWORD>(-1))
				{
					CloseHandle(hThread);
					continue;
				}
				CONTEXT ctx = {};
				ctx.ContextFlags = CONTEXT_DEBUG_REGISTERS;
				if (GetThreadContext(hThread, &ctx))
				{
					if (ctx.Dr0 || ctx.Dr1 || ctx.Dr2 || ctx.Dr3)
					{
						ResumeThread(hThread);
						CloseHandle(hThread);
						CloseHandle(snap);
						SecurityFailure::Trigger("Hardware breakpoint detected");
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
					// Late-loaded file-backed modules are common (overlays, IME, GPU hooks).
					// Only fail if the module has no stable backing path at all.
					if (!IsSystemModulePath(me.szExePath) && !HasBackedModulePath(me.szExePath))
					{
						CloseHandle(snap);
						SecurityFailure::Trigger("Anonymous or non-file-backed module detected");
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
		if (!hGame)
			return false;
		if (g_gameState != nullptr)
			return true;

		IntegrityCheck::ProtectedModuleState* state = nullptr;
		if (!IntegrityCheck::CreateRuntimeModuleState(hGame, state))
			return false;

		g_gameState = EncodePointer(state);
		return true;
	}

	static void VerifyGameText()
	{
		if (!g_gameState)
			return;

		auto* state = static_cast<IntegrityCheck::ProtectedModuleState*>(DecodePointer(g_gameState));
		if (!IntegrityCheck::VerifyModuleState(state))
			SecurityFailure::Trigger("Game text verification failed");
	}

	static DWORD WINAPI WatchdogProc(LPVOID)
	{
		if (pNtSetInformationThread)
			pNtSetInformationThread(GetCurrentThread(), 0x11, nullptr, 0);

		while (g_running.load())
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
		if (!ResolveNtdll())
			return false;
		return true;
	}

	static void StartWatchdog()
	{
		CaptureModuleSnapshot();
		if (!CaptureGameBaseline())
			SecurityFailure::Record("Failed to capture game baseline; skipping game text verification");
		g_running.store(true);
		g_watchdogThread = CreateThread(
			nullptr, 0, WatchdogProc, nullptr, 0, nullptr);
	}

	static void StopWatchdog()
	{
		g_running.store(false);
		if (g_watchdogThread)
		{
			WaitForSingleObject(g_watchdogThread, 2000);
			CloseHandle(g_watchdogThread);
			g_watchdogThread = nullptr;
		}
	}
}
