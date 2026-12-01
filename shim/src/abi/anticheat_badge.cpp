#include "abi/anticheat_badge.hpp"

#include <windows.h>

#include <cstring>
#include <mutex>

#include "abi/anticheat_publish.hpp"
#include "abi/bg_anticheat.h"
#include "core/boot.hpp"

namespace anticheat_badge {
namespace {

constexpr char k_class[] = "RobRunAcBadge";
constexpr int k_margin = 16;
constexpr int k_pad_x = 12;
constexpr int k_pad_y = 6;
constexpr int k_radius = 8;
constexpr BYTE k_alpha = 228;
constexpr DWORD k_poll_ms = 250;

constexpr COLORREF k_face = RGB(11, 13, 17);
constexpr COLORREF k_muted = RGB(140, 150, 164);
constexpr COLORREF k_good = RGB(72, 211, 173);
constexpr COLORREF k_warn = RGB(240, 184, 88);
constexpr COLORREF k_bad = RGB(240, 104, 104);

std::mutex g_life_lock;
HANDLE g_thread = nullptr;
HANDLE g_stop = nullptr;

HWND g_window = nullptr;
HFONT g_font = nullptr;
bg_ac_indicator g_shown = BG_AC_INDICATOR_NONE;
bool g_shown_valid = false;

struct Visual {
    const char* text;
    COLORREF color;
};

Visual visual_for(bg_ac_indicator indicator) {
    switch (indicator) {
        case BG_AC_INDICATOR_UNDETECTED:
            return {"UNDETECTED", k_good};
        case BG_AC_INDICATOR_DETECTED:
            return {"DETECTED", k_bad};
        case BG_AC_INDICATOR_WAITING:
            return {"WAITING", k_warn};
        case BG_AC_INDICATOR_UNPROTECTED:
            return {"UNPROTECTED", k_warn};
        case BG_AC_INDICATOR_NONE:
        default:
            return {"NO SESSION", k_muted};
    }
}

void paint(HWND hwnd) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd, &ps);

    RECT rect{};
    GetClientRect(hwnd, &rect);

    HBRUSH brush = CreateSolidBrush(k_face);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);

    const Visual visual = visual_for(g_shown);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_font);
    SetTextColor(dc, visual.color);
    DrawTextA(dc, visual.text, -1, &rect,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    HPEN pen = CreatePen(PS_SOLID, 1, visual.color);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, 0, 0, rect.right - 1, rect.bottom - 1, k_radius, k_radius);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);

    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_PAINT:
            paint(hwnd);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        default:
            break;
    }
    return DefWindowProcA(hwnd, message, wparam, lparam);
}

void place(int width, int height) {
    RECT work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    const int x = work.right - width - k_margin;
    const int y = work.top + k_margin;
    SetWindowPos(g_window, HWND_TOPMOST, x, y, width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void show(bg_ac_indicator indicator) {
    if (!g_window) return;
    if (g_shown_valid && indicator == g_shown) return;

    g_shown = indicator;
    g_shown_valid = true;

    const Visual visual = visual_for(indicator);
    HDC dc = GetDC(g_window);
    SelectObject(dc, g_font);
    SIZE size{};
    GetTextExtentPoint32A(dc, visual.text, static_cast<int>(std::strlen(visual.text)), &size);
    ReleaseDC(g_window, dc);

    place(size.cx + k_pad_x * 2, size.cy + k_pad_y * 2);
    InvalidateRect(g_window, nullptr, FALSE);
}

DWORD WINAPI thread_proc(LPVOID) {
    WNDCLASSA cls{};
    cls.style = CS_HREDRAW | CS_VREDRAW;
    cls.lpfnWndProc = proc;
    cls.hInstance = GetModuleHandleA(nullptr);
    cls.hCursor = nullptr;
    cls.hbrBackground = nullptr;
    cls.lpszClassName = k_class;
    if (!RegisterClassA(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        shim_log("proxy: badge: RegisterClass failed error=%lu",
                 static_cast<unsigned long>(GetLastError()));
        return 0;
    }

    g_font = CreateFontA(-13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                         DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    if (!g_font) g_font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

    g_window = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
                                   WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                               k_class, "AC", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr,
                               cls.hInstance, nullptr);
    if (!g_window) {
        shim_log("proxy: badge: CreateWindowEx failed error=%lu",
                 static_cast<unsigned long>(GetLastError()));
        if (g_font && g_font != GetStockObject(DEFAULT_GUI_FONT)) DeleteObject(g_font);
        g_font = nullptr;
        return 0;
    }
    SetLayeredWindowAttributes(g_window, 0, k_alpha, LWA_ALPHA);

    for (;;) {
        const DWORD wait = MsgWaitForMultipleObjects(1, &g_stop, FALSE, k_poll_ms, QS_ALLINPUT);
        if (wait == WAIT_OBJECT_0) break;
        if (wait == WAIT_OBJECT_0 + 1) {
            MSG message{};
            while (PeekMessageA(&message, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message);
                DispatchMessageA(&message);
            }
            continue;
        }

        bg_ac_state state{};
        anticheat_publish::snapshot(state);
        show(bg_ac_indicate(GetTickCount64(), &state));
    }

    DestroyWindow(g_window);
    g_window = nullptr;
    if (g_font && g_font != GetStockObject(DEFAULT_GUI_FONT)) DeleteObject(g_font);
    g_font = nullptr;
    UnregisterClassA(k_class, cls.hInstance);
    return 0;
}

}  // namespace

void start() {
    const std::lock_guard<std::mutex> guard(g_life_lock);
    if (g_thread) return;

    g_stop = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!g_stop) {
        shim_log("proxy: badge: CreateEvent failed error=%lu",
                 static_cast<unsigned long>(GetLastError()));
        return;
    }
    g_thread = CreateThread(nullptr, 0, thread_proc, nullptr, 0, nullptr);
    if (!g_thread) {
        shim_log("proxy: badge: CreateThread failed error=%lu",
                 static_cast<unsigned long>(GetLastError()));
        CloseHandle(g_stop);
        g_stop = nullptr;
        return;
    }
    shim_log("proxy: badge: thread started");
}

void stop() {
    HANDLE thread = nullptr;
    {
        const std::lock_guard<std::mutex> guard(g_life_lock);
        thread = g_thread;
        if (g_stop) SetEvent(g_stop);
    }
    if (!thread) return;

    WaitForSingleObject(thread, 2000);
    const std::lock_guard<std::mutex> guard(g_life_lock);
    CloseHandle(thread);
    if (g_stop) CloseHandle(g_stop);
    g_thread = nullptr;
    g_stop = nullptr;
}

}  // namespace anticheat_badge
