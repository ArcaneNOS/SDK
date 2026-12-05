#include <Windows.h>
#include <stdint.h>
#include <string.h>

typedef struct ArcaneTrampolineHandle
{
    void* target;
    void* hook;
    void* trampoline;
    unsigned char* original_bytes;
    unsigned char* nop_bytes;
    uint32_t len;
    int execute_original_bytes;
} ArcaneTrampolineHandle;

enum
{
    ARCANE_PUSHAD = 0x60,
    ARCANE_PUSHFD = 0x9C,
    ARCANE_CALL = 0xE8,
    ARCANE_POPFD = 0x9D,
    ARCANE_POPAD = 0x61,
    ARCANE_JMP = 0xE9,
    ARCANE_NOP = 0x90,
    ARCANE_TRAMPOLINE_SIZE = 14,
};

static int arcane_create_trampoline(ArcaneTrampolineHandle* handle)
{
    DWORD old_protect;
    uint32_t trampoline_size = handle->len + ARCANE_TRAMPOLINE_SIZE;
    uint32_t push_regs_addr;
    uint32_t hook_call_addr;
    uint32_t pop_regs_addr;
    uint32_t bytes_backup_addr;
    uint32_t jump_back_addr;
    uint32_t hook_relative_address;
    uint32_t jump_back_relative_address;

    handle->trampoline = VirtualAlloc(NULL, trampoline_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (handle->trampoline == NULL)
    {
        return 0;
    }

    push_regs_addr = (uint32_t)handle->trampoline;
    hook_call_addr = push_regs_addr + 2;
    pop_regs_addr = hook_call_addr + 5;
    bytes_backup_addr = pop_regs_addr + 2;
    jump_back_addr = bytes_backup_addr + handle->len;
    hook_relative_address = (uint32_t)handle->hook - hook_call_addr - 5;
    jump_back_relative_address = (uint32_t)handle->target + handle->len - jump_back_addr - 5;

    *(BYTE*)push_regs_addr = ARCANE_PUSHAD;
    *(BYTE*)(push_regs_addr + 1) = ARCANE_PUSHFD;
    *(BYTE*)hook_call_addr = ARCANE_CALL;
    *(DWORD*)(hook_call_addr + 1) = hook_relative_address;
    *(BYTE*)pop_regs_addr = ARCANE_POPFD;
    *(BYTE*)(pop_regs_addr + 1) = ARCANE_POPAD;

    if (handle->execute_original_bytes)
    {
        if (memcpy_s((void*)bytes_backup_addr, handle->len, handle->original_bytes, handle->len) != 0)
        {
            VirtualFree(handle->trampoline, 0, MEM_RELEASE);
            handle->trampoline = NULL;
            return 0;
        }
    }
    else if (memcpy_s((void*)bytes_backup_addr, handle->len, handle->nop_bytes, handle->len) != 0)
    {
        VirtualFree(handle->trampoline, 0, MEM_RELEASE);
        handle->trampoline = NULL;
        return 0;
    }

    *(BYTE*)jump_back_addr = ARCANE_JMP;
    *(DWORD*)(jump_back_addr + 1) = jump_back_relative_address;

    if (!VirtualProtect(handle->trampoline, trampoline_size, PAGE_EXECUTE_READ, &old_protect))
    {
        VirtualFree(handle->trampoline, 0, MEM_RELEASE);
        handle->trampoline = NULL;
        return 0;
    }

    FlushInstructionCache(GetCurrentProcess(), handle->trampoline, trampoline_size);
    return 1;
}

static int arcane_hook_function(ArcaneTrampolineHandle* handle)
{
    DWORD old_protect;
    uint32_t relative_address;

    if (!VirtualProtect(handle->target, handle->len, PAGE_EXECUTE_READWRITE, &old_protect))
    {
        return 0;
    }

    if (memcpy_s(handle->original_bytes, handle->len, handle->target, handle->len) != 0)
    {
        return 0;
    }

    if (!arcane_create_trampoline(handle))
    {
        return 0;
    }

    memset(handle->target, ARCANE_NOP, handle->len);
    *(BYTE*)handle->target = ARCANE_JMP;
    relative_address = (uint32_t)handle->trampoline - (uint32_t)handle->target - 5;
    *(DWORD*)((uint32_t)handle->target + 1) = relative_address;
    FlushInstructionCache(GetCurrentProcess(), handle->target, handle->len);
    VirtualProtect(handle->target, handle->len, old_protect, &old_protect);
    return 1;
}

__declspec(dllexport) ArcaneTrampolineHandle* arcane_install_trampoline(
    void* target,
    const void* hook,
    uint32_t len,
    int execute_original_bytes)
{
    ArcaneTrampolineHandle* handle;
    uint32_t index;

    if (target == NULL || hook == NULL || len < 5)
    {
        return NULL;
    }

    handle = (ArcaneTrampolineHandle*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(ArcaneTrampolineHandle));
    if (handle == NULL)
    {
        return NULL;
    }

    handle->original_bytes = (unsigned char*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, len);
    handle->nop_bytes = (unsigned char*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, len);
    if (handle->original_bytes == NULL || handle->nop_bytes == NULL)
    {
        HeapFree(GetProcessHeap(), 0, handle->original_bytes);
        HeapFree(GetProcessHeap(), 0, handle->nop_bytes);
        HeapFree(GetProcessHeap(), 0, handle);
        return NULL;
    }

    for (index = 0; index < len; ++index)
    {
        handle->nop_bytes[index] = ARCANE_NOP;
    }

    handle->target = target;
    handle->hook = (void*)hook;
    handle->len = len;
    handle->execute_original_bytes = execute_original_bytes;

    if (!arcane_hook_function(handle))
    {
        HeapFree(GetProcessHeap(), 0, handle->original_bytes);
        HeapFree(GetProcessHeap(), 0, handle->nop_bytes);
        HeapFree(GetProcessHeap(), 0, handle);
        return NULL;
    }

    return handle;
}

__declspec(dllexport) int arcane_remove_trampoline(ArcaneTrampolineHandle* handle)
{
    DWORD old_protect;
    int ok = 1;

    if (handle == NULL)
    {
        return 1;
    }

    if (!VirtualProtect(handle->target, handle->len, PAGE_EXECUTE_READWRITE, &old_protect))
    {
        ok = 0;
    }
    else
    {
        if (memcpy_s(handle->target, handle->len, handle->original_bytes, handle->len) != 0)
        {
            ok = 0;
        }
        FlushInstructionCache(GetCurrentProcess(), handle->target, handle->len);
        VirtualProtect(handle->target, handle->len, old_protect, &old_protect);
    }

    if (handle->trampoline != NULL)
    {
        VirtualFree(handle->trampoline, 0, MEM_RELEASE);
    }
    HeapFree(GetProcessHeap(), 0, handle->original_bytes);
    HeapFree(GetProcessHeap(), 0, handle->nop_bytes);
    HeapFree(GetProcessHeap(), 0, handle);
    return ok;
}
