#define NOMINMAX
#include <Windows.h>
#include <gdiplus.h>
#include <objidl.h>

#include <algorithm>

#include "embedded_splash_png.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")

using namespace Gdiplus;

namespace
{
constexpr wchar_t kWindowClassName[] = L"ArcaneEmbeddedSplashWindow";
constexpr wchar_t kWindowTitle[] = L"Arcane Splash";
constexpr UINT_PTR kPollTimerId = 1;
constexpr UINT kPollIntervalMs = 50;
constexpr int kFallbackWidth = 1280;
constexpr int kFallbackHeight = 500;
constexpr int kDefaultScalePercent = 50;

struct SplashState
{
    LONG started = 0;
    LONG hide_requested = 0;
    DWORD min_ms = 500;
    DWORD thread_id = 0;
    ULONGLONG started_at = 0;
    HWND window = nullptr;
    Bitmap* bitmap = nullptr;
    ULONG_PTR gdiplus_token = 0;
};

SplashState g_state;
}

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

static bool load_embedded_bitmap()
{
    GdiplusStartupInput startup_input{};
    HGLOBAL memory = nullptr;
    void* locked = nullptr;
    IStream* stream = nullptr;

    if (GdiplusStartup(&g_state.gdiplus_token, &startup_input, nullptr) != Ok)
    {
        g_state.gdiplus_token = 0;
        return false;
    }

    memory = GlobalAlloc(GMEM_MOVEABLE, kArcaneEmbeddedSplashPngLength);
    if (memory == nullptr)
    {
        cleanup_bitmap();
        return false;
    }

    locked = GlobalLock(memory);
    if (locked == nullptr)
    {
        GlobalFree(memory);
        cleanup_bitmap();
        return false;
    }

    memcpy(locked, kArcaneEmbeddedSplashPng, kArcaneEmbeddedSplashPngLength);
    GlobalUnlock(memory);

    if (CreateStreamOnHGlobal(memory, TRUE, &stream) != S_OK)
    {
        GlobalFree(memory);
        cleanup_bitmap();
        return false;
    }

    g_state.bitmap = Bitmap::FromStream(stream, FALSE);
    stream->Release();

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
        if (InterlockedCompareExchange(&g_state.hide_requested, 0, 0) != 0 &&
            (GetTickCount64() - g_state.started_at) >= g_state.min_ms)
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
        g_state.window = nullptr;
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

static DWORD WINAPI splash_thread_proc(LPVOID param)
{
    HINSTANCE instance = static_cast<HINSTANCE>(param);
    MSG message{};
    HWND window = nullptr;

    load_embedded_bitmap();
    window = create_window(instance);
    if (window == nullptr)
    {
        cleanup_bitmap();
        InterlockedExchange(&g_state.started, 0);
        return 1;
    }

    g_state.window = window;
    g_state.started_at = GetTickCount64();
    ShowWindow(window, SW_SHOWNOACTIVATE);
    UpdateWindow(window);

    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    cleanup_bitmap();
    g_state.thread_id = 0;
    InterlockedExchange(&g_state.started, 0);
    InterlockedExchange(&g_state.hide_requested, 0);
    return 0;
}

extern "C" __declspec(dllexport) void arcane_start_embedded_splash(void* module_handle)
{
    HANDLE thread_handle = nullptr;

    if (InterlockedCompareExchange(&g_state.started, 1, 0) != 0)
    {
        return;
    }

    InterlockedExchange(&g_state.hide_requested, 0);
    thread_handle =
        CreateThread(nullptr, 0, splash_thread_proc, module_handle, 0, &g_state.thread_id);
    if (thread_handle == nullptr)
    {
        InterlockedExchange(&g_state.started, 0);
        return;
    }

    CloseHandle(thread_handle);
}

extern "C" __declspec(dllexport) void arcane_request_embedded_splash_close(void)
{
    InterlockedExchange(&g_state.hide_requested, 1);
    if (g_state.window != nullptr)
    {
        PostMessageW(g_state.window, WM_TIMER, kPollTimerId, 0);
    }
}
