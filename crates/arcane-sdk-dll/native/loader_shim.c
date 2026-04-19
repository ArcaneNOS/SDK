#include <Windows.h>
#include <ctype.h>
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <string.h>

#pragma optimize("", off)

typedef void (__cdecl *arcane_process_attach_fn)(void* module_handle);
typedef void (__cdecl *arcane_lifecycle_fn)(void* module_handle);
typedef unsigned long (__cdecl *arcane_run_main_thread_fn)(void* module_handle);

static HMODULE g_shim_module = NULL;
static HMODULE g_pinned_shim_module = NULL;
static HMODULE g_backend_module = NULL;
static arcane_process_attach_fn g_backend_process_attach = NULL;
static arcane_lifecycle_fn g_backend_on_show = NULL;
static arcane_lifecycle_fn g_backend_on_free = NULL;
static arcane_run_main_thread_fn g_backend_run_main_thread = NULL;
static LONG g_worker_started = 0;
static LONG g_show_seen = 0;
static LONG g_show_forwarded = 0;
static LONG g_console_initialized = 0;
static LONG g_splash_helper_started = 0;

__declspec(dllexport) void ShowNostaleSplash(void);
__declspec(dllexport) void FreeNostaleSplash(void);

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

    if (GetModuleFileNameA(g_shim_module, buffer, buffer_len) == 0)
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
    char env_value[32];
    int parsed_value;
    int config_value;

    if (!arcane_should_enable_backend())
    {
        return 0;
    }

    if (GetEnvironmentVariableA("ARCANE_ENABLE_CONSOLE", env_value, sizeof(env_value)) > 0 &&
        arcane_parse_bool_value(env_value, &parsed_value))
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

static void arcane_console_log(const char* message)
{
    if (InterlockedCompareExchange(&g_console_initialized, 1, 1) == 0)
    {
        return;
    }

    fprintf(stderr, "%s\n", message);
}

static int arcane_backend_path(char* buffer, DWORD buffer_len)
{
    char* tail;

    if (buffer == NULL || buffer_len == 0)
    {
        return 0;
    }

    if (GetModuleFileNameA(g_shim_module, buffer, buffer_len) == 0)
    {
        return 0;
    }

    tail = strrchr(buffer, '\\');
    if (tail == NULL)
    {
        return 0;
    }

    *(tail + 1) = '\0';
    if (lstrlenA(buffer) + lstrlenA("arcane_sdk_dll.dll") + 1 >= (int)buffer_len)
    {
        return 0;
    }

    lstrcatA(buffer, "arcane_sdk_dll.dll");
    return 1;
}

static int arcane_splash_helper_path(char* buffer, DWORD buffer_len)
{
    char* tail;

    if (buffer == NULL || buffer_len == 0)
    {
        return 0;
    }

    if (GetModuleFileNameA(g_shim_module, buffer, buffer_len) == 0)
    {
        return 0;
    }

    tail = strrchr(buffer, '\\');
    if (tail == NULL)
    {
        return 0;
    }

    *(tail + 1) = '\0';
    if (lstrlenA(buffer) + lstrlenA("arcane_splash_helper.exe") + 1 >= (int)buffer_len)
    {
        return 0;
    }

    lstrcatA(buffer, "arcane_splash_helper.exe");
    return 1;
}

static int arcane_splash_image_path(char* buffer, DWORD buffer_len)
{
    char* tail;

    if (buffer == NULL || buffer_len == 0)
    {
        return 0;
    }

    if (GetModuleFileNameA(g_shim_module, buffer, buffer_len) == 0)
    {
        return 0;
    }

    tail = strrchr(buffer, '\\');
    if (tail == NULL)
    {
        return 0;
    }

    *(tail + 1) = '\0';
    if (lstrlenA(buffer) + lstrlenA("config\\splash.png") + 1 >= (int)buffer_len)
    {
        return 0;
    }

    lstrcatA(buffer, "config\\splash.png");
    return 1;
}

static void arcane_start_splash_helper(void)
{
    char helper_path[MAX_PATH];
    char image_path[MAX_PATH];
    char command_line[2048];
    STARTUPINFOA startup_info;
    PROCESS_INFORMATION process_info;

    if (!arcane_should_enable_backend())
    {
        return;
    }

    if (InterlockedCompareExchange(&g_splash_helper_started, 1, 0) != 0)
    {
        return;
    }

    if (!arcane_splash_helper_path(helper_path, MAX_PATH))
    {
        arcane_console_log("loader_shim: failed resolving splash helper path");
        InterlockedExchange(&g_splash_helper_started, 0);
        return;
    }

    if (!arcane_splash_image_path(image_path, MAX_PATH))
    {
        arcane_console_log("loader_shim: failed resolving splash image path");
        InterlockedExchange(&g_splash_helper_started, 0);
        return;
    }

    ZeroMemory(&startup_info, sizeof(startup_info));
    ZeroMemory(&process_info, sizeof(process_info));
    startup_info.cb = sizeof(startup_info);

    wsprintfA(
        command_line,
        "\"%s\" --client-pid=%lu --image=\"%s\" --min-ms=500",
        helper_path,
        GetCurrentProcessId(),
        image_path);

    if (!CreateProcessA(
            helper_path,
            command_line,
            NULL,
            NULL,
            FALSE,
            0,
            NULL,
            NULL,
            &startup_info,
            &process_info))
    {
        arcane_console_log("loader_shim: failed starting splash helper");
        InterlockedExchange(&g_splash_helper_started, 0);
        return;
    }

    CloseHandle(process_info.hThread);
    CloseHandle(process_info.hProcess);
}

static int arcane_load_backend(void)
{
    char backend_path[MAX_PATH];

    if (!arcane_should_enable_backend())
    {
        return 0;
    }

    if (g_backend_module != NULL)
    {
        return 1;
    }

    if (!arcane_backend_path(backend_path, MAX_PATH))
    {
        arcane_console_log("loader_shim: failed resolving backend path");
        return 0;
    }

    g_backend_module = LoadLibraryA(backend_path);
    if (g_backend_module == NULL)
    {
        arcane_console_log("loader_shim: failed loading arcane_sdk_dll.dll");
        return 0;
    }

    g_backend_process_attach =
        (arcane_process_attach_fn)GetProcAddress(g_backend_module, "arcane_process_attach");
    g_backend_on_show =
        (arcane_lifecycle_fn)GetProcAddress(g_backend_module, "arcane_on_show_nostale_splash");
    g_backend_on_free =
        (arcane_lifecycle_fn)GetProcAddress(g_backend_module, "arcane_on_free_nostale_splash");
    g_backend_run_main_thread =
        (arcane_run_main_thread_fn)GetProcAddress(g_backend_module, "arcane_run_main_thread");

    if (g_backend_process_attach == NULL ||
        g_backend_on_show == NULL ||
        g_backend_on_free == NULL ||
        g_backend_run_main_thread == NULL)
    {
        arcane_console_log("loader_shim: backend exports are incomplete");
        FreeLibrary(g_backend_module);
        g_backend_module = NULL;
        g_backend_process_attach = NULL;
        g_backend_on_show = NULL;
        g_backend_on_free = NULL;
        g_backend_run_main_thread = NULL;
        return 0;
    }

    g_backend_process_attach(g_backend_module);
    return 1;
}

static DWORD WINAPI arcane_thread_proc(LPVOID param)
{
    DWORD code = 0;
    HMODULE backend_module = (HMODULE)param;

    arcane_initialize_console();
    arcane_console_log("loader_shim: backend worker thread started");

    if (g_backend_run_main_thread != NULL)
    {
        __try
        {
            code = g_backend_run_main_thread(backend_module);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            code = GetExceptionCode();
        }
    }

    if (code != 0)
    {
        char buffer[128];
        wsprintfA(buffer, "loader_shim: backend worker thread exited with code 0x%08lX", code);
        arcane_console_log(buffer);
    }

    if (backend_module != NULL)
    {
        FreeLibrary(backend_module);
        g_backend_module = NULL;
    }

    if (g_pinned_shim_module != NULL)
    {
        FreeLibraryAndExitThread(g_pinned_shim_module, code);
    }

    return code;
}

static void arcane_show_impl(void)
{
    if (!arcane_should_enable_backend())
    {
        return;
    }

    arcane_start_splash_helper();
    InterlockedExchange(&g_show_seen, 1);
    if (arcane_load_backend())
    {
        arcane_console_log("loader_shim: forwarding ShowNostaleSplash to backend");
        InterlockedExchange(&g_show_forwarded, 1);
        g_backend_on_show(g_backend_module);
    }
}

static void arcane_free_impl(void)
{
    HANDLE thread_handle = NULL;

    if (arcane_load_backend())
    {
        if (InterlockedCompareExchange(&g_show_seen, 0, 0) != 0 &&
            InterlockedCompareExchange(&g_show_forwarded, 0, 0) == 0 &&
            g_backend_on_show != NULL)
        {
            /* Fallback for cases where the backend was not yet available during Show. */
            InterlockedExchange(&g_show_forwarded, 1);
            g_backend_on_show(g_backend_module);
        }
        g_backend_on_free(g_backend_module);

        if (InterlockedCompareExchange(&g_worker_started, 1, 0) == 0)
        {
            if (GetModuleHandleExA(
                    GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                    (LPCSTR)&FreeNostaleSplash,
                    &g_pinned_shim_module))
            {
                thread_handle = CreateThread(NULL, 0, arcane_thread_proc, g_backend_module, 0, NULL);
                if (thread_handle != NULL)
                {
                    arcane_console_log("loader_shim: backend worker thread created");
                    CloseHandle(thread_handle);
                }
                else
                {
                    arcane_console_log("loader_shim: failed creating backend worker thread");
                }
            }
        }
    }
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
        g_shim_module = (HMODULE)module;
        DisableThreadLibraryCalls(module);
    }

    return TRUE;
}
