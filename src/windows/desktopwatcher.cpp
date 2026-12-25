#include "desktopwatcher.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>

namespace Snowfall::Win
{

namespace
{
Rect toRect(const RECT &r)
{
    return Rect{double(r.left), double(r.top), double(r.right - r.left), double(r.bottom - r.top)};
}

BOOL CALLBACK onWindow(HWND hwnd, LPARAM param)
{
    auto *list = reinterpret_cast<std::vector<RawWindow> *>(param);
    RawWindow w;
    w.id = reinterpret_cast<std::uint64_t>(hwnd);
    w.visible = IsWindowVisible(hwnd) != FALSE;
    if (!w.visible) {
        return TRUE; // most top-level windows are hidden: skip them early, nothing else to read
    }
    wchar_t cls[128] = {};
    GetClassNameW(hwnd, cls, 128);
    w.className = cls;
    w.ours = w.className == OverlayClass;
    w.minimized = IsIconic(hwnd) != FALSE;
    DWORD cloaked = 0;
    w.cloaked = SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked != 0;
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    w.child = (style & WS_CHILD) != 0;
    w.hasFrame = (style & WS_CAPTION) == WS_CAPTION || (style & WS_THICKFRAME) != 0;
    w.toolWindow = (ex & WS_EX_TOOLWINDOW) != 0;
    w.noActivate = (ex & WS_EX_NOACTIVATE) != 0;
    w.appWindow = (ex & WS_EX_APPWINDOW) != 0;
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) {
        GetWindowRect(hwnd, &r);
    }
    w.rect = toRect(r);
    list->push_back(std::move(w));
    return TRUE;
}

BOOL CALLBACK onMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM param)
{
    auto *list = reinterpret_cast<std::vector<RawMonitor> *>(param);
    MONITORINFO info{};
    info.cbSize = sizeof info;
    if (GetMonitorInfoW(monitor, &info)) {
        list->push_back(RawMonitor{toRect(info.rcMonitor), toRect(info.rcWork)});
    }
    return TRUE;
}
} // namespace

DesktopSnapshot captureDesktop()
{
    DesktopSnapshot s;
    s.topToBottom.reserve(128);
    EnumWindows(onWindow, reinterpret_cast<LPARAM>(&s.topToBottom));
    EnumDisplayMonitors(nullptr, nullptr, onMonitor, reinterpret_cast<LPARAM>(&s.monitors));
    s.foreground = reinterpret_cast<std::uint64_t>(GetForegroundWindow());
    return s;
}

bool windowExists(std::uint64_t id)
{
    return IsWindow(reinterpret_cast<HWND>(id)) != FALSE;
}

QString windowTitle(std::uint64_t id)
{
    wchar_t buf[256] = {};
    const int n = InternalGetWindowText(reinterpret_cast<HWND>(id), buf, 256);
    return QString::fromWCharArray(buf, n);
}

} // namespace Snowfall::Win
