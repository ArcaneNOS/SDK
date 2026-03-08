#pragma once
#include <Windows.h>
#include <iostream>
#include <vector>

class TrampolineHook
{
public:
    TrampolineHook(LPVOID target, LPVOID hook, int len, bool ExecuteOriginalBytes = true);
    ~TrampolineHook();

private:
    bool CreateTrampoline();
    bool HookFunction();
    bool UnHookFunction();

private:
    LPVOID target;
    LPVOID hook;
    LPVOID trampoline;
    std::vector<BYTE> originalBytes;
    std::vector<BYTE> nopArray;
    int len;
    bool executeOriginalBytes;
};
