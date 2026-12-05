#define NOMINMAX
#include <Windows.h>
#include <shellapi.h>
#include <gdiplus.h>

#include <algorithm>
#include <string>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")

using namespace Gdiplus;

namespace
{
constexpr wchar_t kWindowClassName[] = L"ArcaneSplashHelperWindow";
constexpr wchar_t kWindowTitle[] = L"Arcane Splash";
constexpr UINT_PTR kPollTimerId = 1;
constexpr UINT kPollIntervalMs = 50;
constexpr int kFallbackWidth = 1280;
constexpr int kFallbackHeight = 500;
constexpr int kDefaultScalePercent = 50;
constexpr int kMinimumWindowWidth = 640;
constexpr int kMinimumWindowHeight = 360;
}

struct SplashState
{
    DWORD client_pid = 0;
    DWORD min_ms = 500;
    ULONGLONG started_at = 0;
    HANDLE client_process = nullptr;
    Bitmap* bitmap = nullptr;
    ULONG_PTR gdiplus_token = 0;
};

static SplashState g_state;

static void cleanup_bitmap()
{
    if (g_state.bitmap != nullptr)
    {
        delete g_state.bitmap;
        g_state.bitmap = nullptr;
    }

    if (g_state.gdiplus_token != 0)
    {
        GdiplusShutdown(g_state.gdiplus_token);
        g_state.gdiplus_token = 0;
    }
}

static bool parse_u32(const wchar_t* text, DWORD& value)
{
    wchar_t* end = nullptr;
    unsigned long number = wcstoul(text, &end, 10);
    if (end == text || (end != nullptr && *end != L'\0'))
    {
        return false;
    }

    value = static_cast<DWORD>(number);
    return true;
}

static bool parse_arguments(std::wstring& image_path)
{
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == nullptr)
    {
        return false;
    }

    for (int i = 1; i < argc; ++i)
    {
        const std::wstring arg = argv[i];
        if (arg.rfind(L"--client-pid=", 0) == 0)
        {
            DWORD pid = 0;
            if (parse_u32(arg.c_str() + 13, pid))
            {
                g_state.client_pid = pid;
            }
        }
        else if (arg.rfind(L"--image=", 0) == 0)
        {
            image_path = arg.substr(8);
        }
        else if (arg.rfind(L"--min-ms=", 0) == 0)
        {
            DWORD min_ms = 0;
            if (parse_u32(arg.c_str() + 9, min_ms))
            {
                g_state.min_ms = min_ms;
            }
        }
    }

    LocalFree(argv);
    return g_state.client_pid != 0;
}

static bool load_bitmap(const std::wstring& image_path)
{
    GdiplusStartupInput startup_input;

    if (image_path.empty())
    {
        return false;
    }

    if (GdiplusStartup(&g_state.gdiplus_token, &startup_input, nullptr) != Ok)
    {
        g_state.gdiplus_token = 0;
        return false;
    }

    g_state.bitmap = Bitmap::FromFile(image_path.c_str(), FALSE);
    if (g_state.bitmap == nullptr || g_state.bitmap->GetLastStatus() != Ok)
    {
        cleanup_bitmap();
        return false;
    }

    return true;
}

static void draw_fallback(HDC hdc, const RECT& rect)
{
    HBRUSH brush = CreateSolidBrush(RGB(26, 36, 82));
    HFONT font = CreateFontW(
        -56,
        0,
        0,
        0,
        FW_BOLD,
        FALSE,
        FALSE,
        FALSE,
        DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY,
        DEFAULT_PITCH | FF_SWISS,
        L"Segoe UI");
    HFONT old_font = nullptr;
    RECT text_rect = rect;

    FillRect(hdc, &rect, brush);
    DeleteObject(brush);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(244, 213, 123));
    old_font = static_cast<HFONT>(SelectObject(hdc, font));
    DrawTextW(hdc, L"ARCANE", -1, &text_rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, old_font);
    DeleteObject(font);
}

struct FindWindowContext
{
    DWORD pid;
    HWND found;
};

static BOOL CALLBACK enum_windows_proc(HWND hwnd, LPARAM l_param)
{
    FindWindowContext* context = reinterpret_cast<FindWindowContext*>(l_param);
    DWORD pid = 0;
    LONG_PTR style = 0;
    RECT rect{};

    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != context->pid)
    {
        return TRUE;
    }

    if (!IsWindowVisible(hwnd))
    {
        return TRUE;
    }

    if (GetWindow(hwnd, GW_OWNER) != nullptr)
    {
        return TRUE;
    }

    style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    if ((style & WS_CHILD) != 0)
    {
        return TRUE;
    }

    if (!GetWindowRect(hwnd, &rect))
    {
        return TRUE;
    }

    if ((rect.right - rect.left) < kMinimumWindowWidth ||
        (rect.bottom - rect.top) < kMinimumWindowHeight)
    {
        return TRUE;
    }

    context->found = hwnd;
    return FALSE;
}

static bool client_main_window_visible()
{
    FindWindowContext context{};
    context.pid = g_state.client_pid;
    context.found = nullptr;
    EnumWindows(enum_windows_proc, reinterpret_cast<LPARAM>(&context));
    return context.found != nullptr;
}

static bool client_process_exited()
{
    if (g_state.client_process == nullptr)
    {
        return true;
    }

    return WaitForSingleObject(g_state.client_process, 0) == WAIT_OBJECT_0;
}

static LRESULT CALLBACK splash_wnd_proc(HWND hwnd, UINT message, WPARAM w_param, LPARAM l_param)
{
    (void)w_param;
    (void)l_param;

    switch (message)
    {
    case WM_CREATE:
        SetTimer(hwnd, kPollTimerId, kPollIntervalMs, nullptr);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_TIMER:
        if (client_process_exited())
        {
            DestroyWindow(hwnd);
            return 0;
        }

        if ((GetTickCount64() - g_state.started_at) >= g_state.min_ms &&
            client_main_window_visible())
        {
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_PAINT:
    {
        PAINTSTRUCT paint{};
        RECT client_rect{};
        HDC hdc = BeginPaint(hwnd, &paint);
        GetClientRect(hwnd, &client_rect);

        if (g_state.bitmap != nullptr)
        {
            Graphics graphics(hdc);
            graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            graphics.SetSmoothingMode(SmoothingModeHighQuality);
            graphics.DrawImage(
                g_state.bitmap,
                Rect(
                    0,
                    0,
                    client_rect.right - client_rect.left,
                    client_rect.bottom - client_rect.top));
        }
        else
        {
            draw_fallback(hdc, client_rect);
        }

        EndPaint(hwnd, &paint);
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, kPollTimerId);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, message, w_param, l_param);
}

static HWND create_window(HINSTANCE instance)
{
    WNDCLASSEXW window_class{};
    RECT work_area{};
    int width = kFallbackWidth;
    int height = kFallbackHeight;
    int x = 0;
    int y = 0;

    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = splash_wnd_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursor(nullptr, IDC_ARROW);
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    window_class.lpszClassName = kWindowClassName;
    RegisterClassExW(&window_class);

    if (g_state.bitmap != nullptr)
    {
        width = static_cast<int>(g_state.bitmap->GetWidth());
        height = static_cast<int>(g_state.bitmap->GetHeight());
    }

    width = std::max(1, width * kDefaultScalePercent / 100);
    height = std::max(1, height * kDefaultScalePercent / 100);

    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0);

    const int max_width = (work_area.right - work_area.left) * 90 / 100;
    const int max_height = (work_area.bottom - work_area.top) * 90 / 100;

    if (width > max_width)
    {
        height = height * max_width / std::max(1, width);
        width = max_width;
    }
    if (height > max_height)
    {
        width = width * max_height / std::max(1, height);
        height = max_height;
    }

    x = work_area.left + ((work_area.right - work_area.left) - width) / 2;
    y = work_area.top + ((work_area.bottom - work_area.top) - height) / 2;

    return CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kWindowClassName,
        kWindowTitle,
        WS_POPUP,
        x,
        y,
        width,
        height,
        nullptr,
        nullptr,
        instance,
        nullptr);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    std::wstring image_path;
    MSG message{};
    HWND window = nullptr;

    if (!parse_arguments(image_path))
    {
        return 1;
    }

    g_state.client_process = OpenProcess(SYNCHRONIZE, FALSE, g_state.client_pid);
    if (g_state.client_process == nullptr)
    {
        return 1;
    }

    load_bitmap(image_path);
    window = create_window(instance);
    if (window == nullptr)
    {
        cleanup_bitmap();
        CloseHandle(g_state.client_process);
        return 1;
    }

    g_state.started_at = GetTickCount64();
    ShowWindow(window, SW_SHOWNOACTIVATE);
    UpdateWindow(window);

    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    cleanup_bitmap();
    CloseHandle(g_state.client_process);
    g_state.client_process = nullptr;
    return 0;
}
