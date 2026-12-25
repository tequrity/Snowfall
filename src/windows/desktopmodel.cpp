#include "desktopmodel.h"

#include <algorithm>
#include <array>

namespace Snowfall::Win
{

namespace
{
bool intersects(const Rect &a, const Rect &b)
{
    return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}
// Covers b completely (1 px slack: some players leave a hairline).
bool covers(const Rect &a, const Rect &b)
{
    return a.x <= b.x + 1 && a.y <= b.y + 1 && a.right() >= b.right() - 1 && a.bottom() >= b.bottom() - 1;
}
} // namespace

bool isShellWindow(const std::wstring &className)
{
    static const std::array<const wchar_t *, 4> shell{
        L"Progman",                // the desktop (wallpaper and icons)
        L"WorkerW",                // the desktop's worker window
        L"Shell_TrayWnd",          // the taskbar: its top edge is the ground, handled through rcWork
        L"Shell_SecondaryTrayWnd", // the taskbar on other monitors
    };
    return std::any_of(shell.begin(), shell.end(), [&](const wchar_t *c) { return className == c; });
}

WindowRole classify(const RawWindow &w)
{
    if (w.ours || !w.visible || w.minimized || w.cloaked || w.child || w.rect.w <= 0 || w.rect.h <= 0
        || isShellWindow(w.className)) {
        return WindowRole::Ignored;
    }
    if (w.toolWindow || w.noActivate || (!w.hasFrame && !w.appWindow) || w.rect.w < MinCatcherWidth
        || w.rect.h < MinCatcherHeight) {
        return WindowRole::Overlay;
    }
    return WindowRole::Normal;
}

Settings scaledForDisplay(const Settings &settings, double scale)
{
    if (scale <= 1.0) {
        return settings;
    }
    Settings s = settings;
    s.flakeSize *= scale;
    s.fallSpeed *= scale;
    s.windStrength *= scale;
    s.maxDriftHeight *= scale;
    s.maxGroundHeight *= scale;
    s.meltRate *= scale;
    s.density /= scale * scale; // the same number of flakes on the same screen area
    return s;                   // not sanitized on purpose: scaled values may exceed the logical limits
}

DesktopWorld buildWorld(const DesktopSnapshot &snap, AccumulateMode mode, bool hideOverFullscreen)
{
    DesktopWorld world;
    world.screens.reserve(snap.monitors.size());
    for (const RawMonitor &m : snap.monitors) {
        ScreenInfo s;
        s.geometry = m.monitor;
        // Snow lies on the taskbar when it is at the bottom, otherwise on the bottom of the screen.
        s.groundY = m.work.bottom();
        s.groundLeft = m.work.x;
        s.groundRight = m.work.right();
        if (hideOverFullscreen) {
            // The topmost real window on this monitor decides: covering the whole monitor = fullscreen (video, game).
            // Frameless windows count here: fullscreen players and games have no frame.
            for (const RawWindow &w : snap.topToBottom) {
                const WindowRole role = classify(w);
                if (role == WindowRole::Ignored || w.toolWindow || w.noActivate || !intersects(w.rect, m.monitor)) {
                    continue;
                }
                s.hidden = covers(w.rect, m.monitor);
                break;
            }
        }
        world.screens.push_back(s);
    }

    world.windows.reserve(snap.topToBottom.size());
    for (auto it = snap.topToBottom.rbegin(); it != snap.topToBottom.rend(); ++it) {
        const RawWindow &w = *it;
        const WindowRole role = classify(w);
        if (role == WindowRole::Ignored) {
            continue;
        }
        WindowInfo info;
        info.id = w.id;
        info.rect = w.rect;
        info.collects = role == WindowRole::Normal && collectsSnow(mode, w.id == snap.foreground);
        info.occludes = w.className != L"tooltips_class32";
        world.windows.push_back(info);
    }
    return world;
}

} // namespace Snowfall::Win
