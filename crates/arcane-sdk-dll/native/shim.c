#include <Windows.h>
#include <ctype.h>
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <string.h>

#pragma optimize("", off)

extern void arcane_process_attach(void* module_handle);
extern void arcane_on_show_nostale_splash(void* module_handle);
extern void arcane_on_free_nostale_splash(void* module_handle);
extern unsigned long arcane_run_main_thread(void* module_handle);
extern void arcane_show_stock_splash(void);
extern void arcane_free_stock_splash(void);

__declspec(dllexport) void ShowNostaleSplash(void);
__declspec(dllexport) void FreeNostaleSplash(void);

static HMODULE g_module_handle = NULL;
static HMODULE g_pinned_module_handle = NULL;
static LONG g_console_initialized = 0;
static LONG g_worker_started = 0;
static LONG g_process_attach_forwarded = 0;

static int arcane_should_enable_backend(void)
{
    LPCSTR command_line = GetCommandLineA();

    if (command_line == NULL)
    {
        return 1;
    }

    if (strstr(command_line, "--type=") != NULL ||
        strstr(command_line, "--utility-sub-type=") != NULL)
    {
        return 0;
    }

    return 1;
}

static char* arcane_trim(char* value)
{
    char* end;

    while (*value != '\0' && isspace((unsigned char)*value))
    {
        value++;
    }

    end = value + lstrlenA(value);
    while (end > value && isspace((unsigned char)*(end - 1)))
    {
        end--;
    }
    *end = '\0';
    return value;
}

static void arcane_lowercase_in_place(char* value)
{
    while (*value != '\0')
    {
        *value = (char)tolower((unsigned char)*value);
        value++;
    }
}

static int arcane_parse_bool_value(const char* value, int* parsed_value)
{
    char lowered[32];
    size_t length;

    if (value == NULL || parsed_value == NULL)
    {
        return 0;
    }

    length = strlen(value);
    if (length == 0 || length >= sizeof(lowered))
    {
        return 0;
    }

    memcpy(lowered, value, length + 1);
    arcane_lowercase_in_place(lowered);

    if (strcmp(lowered, "1") == 0 ||
        strcmp(lowered, "true") == 0 ||
        strcmp(lowered, "yes") == 0 ||
        strcmp(lowered, "on") == 0)
    {
        *parsed_value = 1;
        return 1;
    }

    if (strcmp(lowered, "0") == 0 ||
        strcmp(lowered, "false") == 0 ||
        strcmp(lowered, "no") == 0 ||
        strcmp(lowered, "off") == 0)
    {
        *parsed_value = 0;
        return 1;
    }

    return 0;
}

static int arcane_config_path(char* buffer, DWORD buffer_len)
{
    char* tail;

    if (buffer == NULL || buffer_len == 0)
    {
        return 0;
    }

    if (GetModuleFileNameA(g_module_handle, buffer, buffer_len) == 0)
    {
        return 0;
    }

    tail = strrchr(buffer, '\\');
    if (tail == NULL)
    {
        return 0;
    }

    *(tail + 1) = '\0';
    if (lstrlenA(buffer) + lstrlenA("config\\arcane-sdk.toml") + 1 >= (int)buffer_len)
    {
        return 0;
    }

    lstrcatA(buffer, "config\\arcane-sdk.toml");
    return 1;
}

static int arcane_read_console_enabled_from_config(void)
{
    char config_path[MAX_PATH];
    FILE* file;
    char line[256];
    char section[64];
    int parsed_value;

    section[0] = '\0';

    if (!arcane_config_path(config_path, MAX_PATH))
    {
        return -1;
    }

    file = fopen(config_path, "rb");
    if (file == NULL)
    {
        return -1;
    }

    while (fgets(line, sizeof(line), file) != NULL)
    {
        char* trimmed = arcane_trim(line);
        char* equals;
        char* key;
        char* value;
        char* comment;

        if (*trimmed == '\0' || *trimmed == '#' || *trimmed == ';')
        {
            continue;
        }

        if (*trimmed == '[')
        {
            char* closing = strchr(trimmed, ']');
            if (closing != NULL)
            {
                *closing = '\0';
                lstrcpynA(section, trimmed + 1, (int)sizeof(section));
                arcane_lowercase_in_place(section);
            }
            continue;
        }

        equals = strchr(trimmed, '=');
        if (equals == NULL)
        {
            continue;
        }

        *equals = '\0';
        key = arcane_trim(trimmed);
        value = arcane_trim(equals + 1);
        comment = strchr(value, '#');
        if (comment != NULL)
        {
            *comment = '\0';
            value = arcane_trim(value);
        }
        comment = strchr(value, ';');
        if (comment != NULL)
        {
            *comment = '\0';
            value = arcane_trim(value);
        }

        arcane_lowercase_in_place(key);

        if ((strcmp(section, "logging") == 0 && strcmp(key, "console_enabled") == 0) ||
            (strcmp(section, "logging.console") == 0 && strcmp(key, "enabled") == 0))
        {
            if (arcane_parse_bool_value(value, &parsed_value))
            {
                fclose(file);
                return parsed_value;
            }
        }
    }

    fclose(file);
    return -1;
}

static int arcane_should_enable_console(void)
{
    char enable_console[8];
    int parsed_value;
    int config_value;

    if (!arcane_should_enable_backend())
    {
        return 0;
    }

    if (GetEnvironmentVariableA("ARCANE_ENABLE_CONSOLE", enable_console, sizeof(enable_console)) > 0 &&
        arcane_parse_bool_value(enable_console, &parsed_value))
    {
        return parsed_value;
    }

    config_value = arcane_read_console_enabled_from_config();
    if (config_value >= 0)
    {
        return config_value;
    }

    return 1;
}

static void arcane_initialize_console(void)
{
    FILE* stream = NULL;

    if (!arcane_should_enable_console())
    {
        return;
    }

    if (InterlockedCompareExchange(&g_console_initialized, 1, 0) != 0)
    {
        return;
    }

    if (!AllocConsole())
    {
        return;
    }

    SetConsoleTitleA("Arcane SDK Debug Console");
    freopen_s(&stream, "CONOUT$", "w", stdout);
    freopen_s(&stream, "CONOUT$", "w", stderr);
    freopen_s(&stream, "CONIN$", "r", stdin);
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    _setmode(_fileno(stdout), _O_TEXT);
    _setmode(_fileno(stderr), _O_TEXT);
}

static DWORD WINAPI arcane_thread_proc(LPVOID param)
{
    DWORD code = 0;

    arcane_initialize_console();
    __try
    {
        code = arcane_run_main_thread(param);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        code = GetExceptionCode();
    }

    if (g_pinned_module_handle != NULL)
    {
        FreeLibraryAndExitThread(g_pinned_module_handle, code);
    }

    return code;
}

static void arcane_start_worker_once(void)
{
    HANDLE thread_handle = NULL;

    if (InterlockedCompareExchange(&g_worker_started, 1, 0) != 0)
    {
        return;
    }

    if (!GetModuleHandleExA(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            (LPCSTR)&FreeNostaleSplash,
            &g_pinned_module_handle))
    {
        g_worker_started = 0;
        return;
    }

    thread_handle = CreateThread(NULL, 0, arcane_thread_proc, g_module_handle, 0, NULL);
    if (thread_handle == NULL)
    {
        g_worker_started = 0;
        if (g_pinned_module_handle != NULL)
        {
            FreeLibrary(g_pinned_module_handle);
            g_pinned_module_handle = NULL;
        }
        return;
    }

    CloseHandle(thread_handle);
}

static __declspec(noinline) void arcane_show_impl(void)
{
    if (arcane_should_enable_backend())
    {
        if (InterlockedCompareExchange(&g_process_attach_forwarded, 1, 0) == 0)
        {
            arcane_process_attach(g_module_handle);
        }
    }
    arcane_on_show_nostale_splash(g_module_handle);
    if (arcane_should_enable_backend())
    {
        arcane_start_worker_once();
        arcane_show_stock_splash();
    }
}

static __declspec(noinline) void arcane_free_impl(void)
{
    if (arcane_should_enable_backend())
    {
        if (InterlockedCompareExchange(&g_process_attach_forwarded, 1, 0) == 0)
        {
            arcane_process_attach(g_module_handle);
        }
        arcane_free_stock_splash();
        arcane_start_worker_once();
    }
    arcane_on_free_nostale_splash(g_module_handle);
}

__declspec(dllexport) void __declspec(naked) ShowNostaleSplash(void)
{
    __asm
    {
        pushad
        pushfd
    }

    arcane_show_impl();

    __asm
    {
        popfd
        popad
        ret
    }
}

__declspec(dllexport) void __declspec(naked) FreeNostaleSplash(void)
{
    __asm
    {
        pushad
        pushfd
    }

    arcane_free_impl();

    __asm
    {
        popfd
        popad
        xor eax, eax
        ret
    }
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved)
{
    (void)reserved;

    if (reason == DLL_PROCESS_ATTACH)
    {
        g_module_handle = (HMODULE)module;
        DisableThreadLibraryCalls(module);
    }

    return TRUE;
}
