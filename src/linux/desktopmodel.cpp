#include "desktopmodel.h"

#include <algorithm>

namespace Snowfall::Linux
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
bool containsPoint(const Rect &r, double x, double y)
{
    return x >= r.x && x < r.right() && y >= r.y && y < r.bottom();
}
bool shown(const RawWindow &w)
{
    return !w.minimized && w.onCurrentDesktop && w.rect.w > 0 && w.rect.h > 0;
}

// Same rule as the KWin effect: the ground lies on the panel that reserves space at the bottom of the screen.
// A floating panel is narrower than its reserved strip and centred in its window; without a panel window the
// ground spans the whole screen at the bottom of the work area.
void placeGround(ScreenInfo &s, const RawScreen &screen, const std::vector<RawWindow> &bottomToTop)
{
    const Rect &g = screen.geometry;
    const bool availableValid = screen.available.w > 0 && screen.available.h > 0 && intersects(screen.available, g);
    const double workBottom = availableValid ? std::min(screen.available.bottom(), g.bottom()) : g.bottom();
    s.groundY = workBottom;
    s.groundLeft = s.groundRight = 0; // whole screen
    const double thickness = g.bottom() - workBottom; // bottom strut reserved by a panel
    if (thickness <= 0) {
        return;
    }
    for (auto it = bottomToTop.rbegin(); it != bottomToTop.rend(); ++it) {
        const RawWindow &w = *it;
        if (w.normal || !shown(w) || !intersects(w.rect, g) || w.rect.bottom() < g.bottom() - 1 || w.rect.h < thickness - 1
            || w.rect.h > g.h / 2 || covers(w.rect, g)) {
            continue;
        }
        const double pad = std::max(0.0, (w.rect.h - thickness) / 2.0);
        s.groundY = w.rect.y + pad;
        s.groundLeft = std::max(g.x, w.rect.x + pad);
        s.groundRight = std::min(g.right(), w.rect.right() - pad);
        return;
    }
}
} // namespace

bool isOwnOverlay(const RawWindow &w, const std::vector<RawScreen> &screens)
{
    if (w.appId.compare(QLatin1String("snowfall-overlay"), Qt::CaseInsensitive) == 0) {
        return true;
    }
    // KWin lists layer-shell surfaces among its windows, named after the executable and typed "normal": a window of
    // ours as big as a screen, not fullscreen, is the overlay (the settings window is never that big).
    const bool ours = w.appId == QLatin1String("snowfall") || w.appId == QLatin1String("org.tequrity.snowfall");
    return ours && !w.fullscreen && std::any_of(screens.begin(), screens.end(), [&](const RawScreen &s) {
               return covers(w.rect, s.geometry);
           });
}

WindowRole classify(const RawWindow &w, const std::vector<RawScreen> &screens)
{
    if (!shown(w) || isOwnOverlay(w, screens)) {
        return WindowRole::Ignored;
    }
    if (!w.normal) {
        // The desktop window (icons on the wallpaper) and full-screen layers are not windows for the snow.
        const bool coversAScreen = std::any_of(screens.begin(), screens.end(), [&](const RawScreen &s) {
            return covers(w.rect, s.geometry);
        });
        return coversAScreen ? WindowRole::Ignored : WindowRole::Overlay;
    }
    if (w.fullscreen || w.rect.w < MinCatcherWidth || w.rect.h < MinCatcherHeight) {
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
    world.screens.reserve(snap.screens.size());
    for (const RawScreen &screen : snap.screens) {
        ScreenInfo s;
        s.geometry = screen.geometry;
        placeGround(s, screen, snap.bottomToTop);
        if (hideOverFullscreen) {
            // The topmost application window on this screen decides: if it is fullscreen, the screen is "busy".
            const Rect &g = screen.geometry;
            for (auto it = snap.bottomToTop.rbegin(); it != snap.bottomToTop.rend(); ++it) {
                const RawWindow &w = *it;
                if (!w.normal || !shown(w) || !intersects(w.rect, g)) {
                    continue;
                }
                s.hidden = w.fullscreen && containsPoint(w.rect, g.x + g.w / 2, g.y + g.h / 2);
                break;
            }
        }
        world.screens.push_back(s);
    }

    world.windows.reserve(snap.bottomToTop.size());
    for (const RawWindow &w : snap.bottomToTop) {
        const WindowRole role = classify(w, snap.screens);
        if (role == WindowRole::Ignored) {
            continue;
        }
        WindowInfo info;
        info.id = w.id;
        info.rect = w.rect;
        info.collects = role == WindowRole::Normal && collectsSnow(mode, w.active);
        info.occludes = true;
        world.windows.push_back(info);
    }
    return world;
}

std::vector<std::uint64_t> WindowTracker::update(const DesktopSnapshot &snapshot)
{
    std::unordered_set<std::uint64_t> present;
    present.reserve(snapshot.bottomToTop.size());
    for (const RawWindow &w : snapshot.bottomToTop) {
        present.insert(w.id);
    }
    std::vector<std::uint64_t> gone;
    for (std::uint64_t id : m_known) {
        if (!present.count(id)) {
            gone.push_back(id);
        }
    }
    m_known = std::move(present);
    std::sort(gone.begin(), gone.end());
    return gone;
}

} // namespace Snowfall::Linux
