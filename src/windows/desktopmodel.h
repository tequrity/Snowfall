// Windows desktop -> simulation world. Pure logic on a snapshot of what Win32 reports, so the rules (which windows
// catch snow, where the ground is, when a screen counts as fullscreen) are unit-tested on any OS.
#pragma once

#include "simulation.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Snowfall::Win
{

/// One top-level window as reported by Win32 (EnumWindows + DWM), physical pixels in virtual-screen coordinates.
struct RawWindow {
    std::uint64_t id = 0;     // HWND
    Rect rect;                // DWMWA_EXTENDED_FRAME_BOUNDS: the visible frame, without the invisible resize border
    std::wstring className;
    bool visible = true;      // IsWindowVisible
    bool minimized = false;   // IsIconic
    bool cloaked = false;     // DWMWA_CLOAKED: hidden UWP window or one on another virtual desktop
    bool child = false;       // WS_CHILD
    bool toolWindow = false;  // WS_EX_TOOLWINDOW (floating palettes, menus, our own overlay)
    bool noActivate = false;  // WS_EX_NOACTIVATE (OSDs, notifications)
    bool hasFrame = false;    // WS_CAPTION or WS_THICKFRAME: an ordinary application window
    bool appWindow = false;   // WS_EX_APPWINDOW: shown on the taskbar even without a frame
    bool ours = false;        // one of Snowfall's overlay windows
};

struct RawMonitor {
    Rect monitor; // rcMonitor
    Rect work;    // rcWork: the monitor minus the taskbar
};

struct DesktopSnapshot {
    std::vector<RawWindow> topToBottom; // EnumWindows order
    std::vector<RawMonitor> monitors;
    std::uint64_t foreground = 0;       // GetForegroundWindow
};

struct DesktopWorld {
    std::vector<ScreenInfo> screens;
    std::vector<WindowInfo> windows; // bottom -> top, as Simulation::setWindows expects
};

enum class WindowRole {
    Ignored,  // not drawn on screen, the desktop, the taskbar, our overlay
    Overlay,  // drawn on top (menus, tooltips, tool palettes): hides snow below it but catches none
    Normal,   // an application window: catches snow
};

/// Minimal size of a window that catches snow (smaller ones are splash screens, popups, widgets).
inline constexpr double MinCatcherWidth = 120.0;
inline constexpr double MinCatcherHeight = 60.0;

WindowRole classify(const RawWindow &w);
/// Shell windows that are part of the desktop itself (wallpaper, taskbar): never treated as windows.
bool isShellWindow(const std::wstring &className);

/// Windows works in physical pixels; at 125-200 % display scaling the sizes and speeds in the settings (meant as
/// logical pixels, like in KDE) are scaled up so snow looks the same as at 100 %. Density is per physical megapixel.
Settings scaledForDisplay(const Settings &settings, double scale);

DesktopWorld buildWorld(const DesktopSnapshot &snapshot, AccumulateMode mode, bool hideOverFullscreen);

} // namespace Snowfall::Win
