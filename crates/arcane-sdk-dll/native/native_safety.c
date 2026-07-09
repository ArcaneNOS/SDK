#include "native_safety.h"

#include <Windows.h>
#include <string.h>

static volatile LONG g_arcane_native_ui_thread_id = 0;
static volatile LONG g_arcane_native_screen_generation = 0;
static volatile LONG g_arcane_native_world_generation = 0;

static int arcane_native_page_allows_read(DWORD protect)
{
    protect &= 0xFFu;
    return protect == PAGE_READONLY ||
        protect == PAGE_READWRITE ||
        protect == PAGE_WRITECOPY ||
        protect == PAGE_EXECUTE_READ ||
        protect == PAGE_EXECUTE_READWRITE ||
        protect == PAGE_EXECUTE_WRITECOPY;
}

static int arcane_native_page_allows_write(DWORD protect)
{
    protect &= 0xFFu;
    return protect == PAGE_READWRITE ||
        protect == PAGE_WRITECOPY ||
        protect == PAGE_EXECUTE_READWRITE ||
        protect == PAGE_EXECUTE_WRITECOPY;
}

static int arcane_native_page_allows_execute(DWORD protect)
{
    protect &= 0xFFu;
    return protect == PAGE_EXECUTE ||
        protect == PAGE_EXECUTE_READ ||
        protect == PAGE_EXECUTE_READWRITE ||
        protect == PAGE_EXECUTE_WRITECOPY;
}

static int arcane_native_walk_pages(
    uintptr_t address,
    size_t size,
    int require_read,
    int require_write,
    int require_execute)
{
    uintptr_t current;
    uintptr_t end;

    if (address == 0 || size == 0)
    {
        return 0;
    }
    end = address + size;
    if (end < address)
    {
        return 0;
    }

    current = address;
    while (current < end)
    {
        MEMORY_BASIC_INFORMATION info;
        uintptr_t region_end;
        DWORD protect;

        if (VirtualQuery((const void*)current, &info, sizeof(info)) == 0 ||
            info.State != MEM_COMMIT ||
            (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
        {
            return 0;
        }
        protect = info.Protect;
        if ((require_read && !arcane_native_page_allows_read(protect)) ||
            (require_write && !arcane_native_page_allows_write(protect)) ||
            (require_execute && !arcane_native_page_allows_execute(protect)))
        {
            return 0;
        }
        region_end = (uintptr_t)info.BaseAddress + info.RegionSize;
        if (region_end <= current)
        {
            return 0;
        }
        current = region_end < end ? region_end : end;
    }
    return 1;
}

int arcane_native_memory_range_has_access(
    uintptr_t address,
    size_t size,
    int require_read,
    int require_write)
{
    return arcane_native_walk_pages(
        address,
        size,
        require_read != 0 || require_write == 0,
        require_write != 0,
        0);
}

int arcane_native_memory_range_has_execute_access(uintptr_t address, size_t size)
{
    return arcane_native_walk_pages(address, size, 0, 0, 1);
}

static int arcane_native_executable_image_range(uintptr_t* base, uintptr_t* end)
{
    HMODULE module;
    uintptr_t image_base;
    IMAGE_DOS_HEADER* dos;
    IMAGE_NT_HEADERS32* nt;

    module = GetModuleHandleW(NULL);
    if (module == NULL)
    {
        return 0;
    }
    image_base = (uintptr_t)module;
    if (!arcane_native_memory_range_has_access(image_base, sizeof(IMAGE_DOS_HEADER), 1, 0))
    {
        return 0;
    }
    dos = (IMAGE_DOS_HEADER*)image_base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0)
    {
        return 0;
    }
    nt = (IMAGE_NT_HEADERS32*)(image_base + (uintptr_t)dos->e_lfanew);
    if (!arcane_native_memory_range_has_access((uintptr_t)nt, sizeof(*nt), 1, 0) ||
        nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.SizeOfImage == 0)
    {
        return 0;
    }
    *base = image_base;
    *end = image_base + nt->OptionalHeader.SizeOfImage;
    return *end > *base;
}

static int arcane_native_vtable_in_image(uintptr_t vtable)
{
    uintptr_t image_base;
    uintptr_t image_end;
    return arcane_native_executable_image_range(&image_base, &image_end) &&
        vtable >= image_base &&
        vtable < image_end &&
        arcane_native_memory_range_has_execute_access(vtable, 1);
}

int arcane_native_lease_validate(
    const ArcaneNativeLease* lease,
    uint32_t current_generation,
    uint32_t current_thread_id,
    size_t required_size,
    int require_write)
{
    uint32_t configured_thread;
    uint32_t screen_generation;
    uint32_t world_generation;

    if (lease == NULL || required_size < sizeof(uintptr_t))
    {
        return 0;
    }
    configured_thread = arcane_native_ui_thread_id();
    screen_generation = arcane_native_screen_generation();
    world_generation = arcane_native_world_generation();
    if (current_thread_id == 0 ||
        lease->ui_thread_id != current_thread_id ||
        (configured_thread != 0 && configured_thread != current_thread_id) ||
        lease->generation != current_generation ||
        (current_generation != screen_generation && current_generation != world_generation))
    {
        return 0;
    }
    if (!arcane_native_memory_range_has_access(
            lease->object,
            required_size,
            1,
            require_write != 0) ||
        lease->expected_vtable == 0 ||
        !arcane_native_vtable_in_image(lease->expected_vtable))
    {
        return 0;
    }
    if (lease->owner != 0 &&
        (!arcane_native_memory_range_has_access(lease->owner, sizeof(uintptr_t), 1, 0) ||
         lease->expected_owner_vtable == 0 ||
         !arcane_native_vtable_in_image(lease->expected_owner_vtable)))
    {
        return 0;
    }
    if (lease->identity_address != 0 &&
        !arcane_native_memory_range_has_access(
            lease->identity_address,
            sizeof(uintptr_t),
            1,
            0))
    {
        return 0;
    }

    __try
    {
        if (*(const uintptr_t*)lease->object != lease->expected_vtable)
        {
            return 0;
        }
        if (lease->owner != 0 &&
            *(const uintptr_t*)lease->owner != lease->expected_owner_vtable)
        {
            return 0;
        }
        if (lease->identity_address != 0 &&
            *(const uintptr_t*)lease->identity_address != lease->identity_value)
        {
            return 0;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    return 1;
}

void arcane_native_lease_clear(ArcaneNativeLease* lease)
{
    if (lease != NULL)
    {
        SecureZeroMemory(lease, sizeof(*lease));
    }
}

void arcane_native_safety_set_context(
    uint32_t ui_thread_id,
    uint32_t screen_generation,
    uint32_t world_generation)
{
    InterlockedExchange(&g_arcane_native_ui_thread_id, (LONG)ui_thread_id);
    InterlockedExchange(&g_arcane_native_screen_generation, (LONG)screen_generation);
    InterlockedExchange(&g_arcane_native_world_generation, (LONG)world_generation);
}

uint32_t arcane_native_ui_thread_id(void)
{
    return (uint32_t)InterlockedCompareExchange(&g_arcane_native_ui_thread_id, 0, 0);
}

uint32_t arcane_native_screen_generation(void)
{
    return (uint32_t)InterlockedCompareExchange(&g_arcane_native_screen_generation, 0, 0);
}

uint32_t arcane_native_world_generation(void)
{
    return (uint32_t)InterlockedCompareExchange(&g_arcane_native_world_generation, 0, 0);
}
