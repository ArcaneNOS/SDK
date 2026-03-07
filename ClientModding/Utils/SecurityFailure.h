#pragma once

#include <windows.h>
#include <intrin.h>
#include <cstdio>

#ifndef FAST_FAIL_FATAL_APP_EXIT
#define FAST_FAIL_FATAL_APP_EXIT 7
#endif

namespace SecurityFailure
{
	static void Record(const char* reason)
	{
		char tempPath[MAX_PATH] = {};
		DWORD len = GetTempPathA(MAX_PATH, tempPath);
		if (len == 0 || len >= MAX_PATH)
			return;

		char logPath[MAX_PATH] = {};
		sprintf_s(logPath, "%sClientModding.security.log", tempPath);

		HANDLE hFile = CreateFileA(logPath, FILE_APPEND_DATA,
			FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
			nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (hFile == INVALID_HANDLE_VALUE)
			return;

		char line[512] = {};
		int writtenLen = sprintf_s(line,
			"pid=%lu tid=%lu tick=%llu reason=%s\r\n",
			GetCurrentProcessId(),
			GetCurrentThreadId(),
			static_cast<unsigned long long>(GetTickCount64()),
			reason ? reason : "unknown");
		if (writtenLen > 0)
		{
			DWORD bytesWritten = 0;
			WriteFile(hFile, line, static_cast<DWORD>(writtenLen), &bytesWritten, nullptr);
		}

		CloseHandle(hFile);
	}

	[[noreturn]] static void Trigger(const char* reason = nullptr)
	{
		Record(reason);
		if (reason != nullptr)
			OutputDebugStringA(reason);

		__try
		{
			RaiseFailFastException(nullptr, nullptr, 0);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
		}

#if defined(_MSC_VER)
		__fastfail(FAST_FAIL_FATAL_APP_EXIT);
#endif

		TerminateProcess(GetCurrentProcess(), 0xC0000409u);
		for (;;)
			Sleep(INFINITE);
	}
}
