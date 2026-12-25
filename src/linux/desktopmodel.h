// Linux desktop -> simulation world. Pure logic on a DesktopSnapshot from a WindowSource, so the rules (which
// windows catch snow, where the ground is, when a screen counts as fullscreen, which windows were closed) are
// unit-tested without any compositor.
#pragma once

#include "simulation.h"
#include "windowsource.h"

#include <cstdint>
#include <unordered_set>
#include <vector>

namespace Snowfall::Linux
{

struct DesktopWorld {
    std::vector<ScreenInfo> screens;
    std::vector<WindowInfo> windows; // bottom -> top, as Simulation::setWindows expects
};

enum class WindowRole {
    Ignored, // not on screen now (minimised, other desktop, empty), or covering a whole screen without being an app
    Overlay, // drawn above (panel, dock, menu, tooltip, small popup): hides snow below it but catches none
    Normal,  // an application window: catches snow
};

/// Minimal size of a window that catches snow (smaller ones are splash screens, popups, widgets).
inline constexpr double MinCatcherWidth = 120.0;
inline constexpr double MinCatcherHeight = 60.0;

/// One of Snowfall's own overlay surfaces as a window source may report it (WM_CLASS / app id
/// "snowfall-overlay", or KWin's view of a layer-shell surface: app id "snowfall", as big as a screen).
bool isOwnOverlay(const RawWindow &w, const std::vector<RawScreen> &screens);
/// `screens` is needed to recognise non-application windows that cover a whole screen (the desktop window of
/// Xfce/Nautilus, full-screen OSD layers): they must not hide every drift.
WindowRole classify(const RawWindow &w, const std::vector<RawScreen> &screens);

/// Sizes and speeds in the settings are logical pixels (as in KDE). When the simulation runs in physical pixels
/// (X11 at 200 % scaling) they are scaled up so snow looks the same; density is per physical megapixel.
Settings scaledForDisplay(const Settings &settings, double scale);

DesktopWorld buildWorld(const DesktopSnapshot &snapshot, AccumulateMode mode, bool hideOverFullscreen);

/// Remembers which windows the simulation has seen and tells which of them were closed for good (missing from the
/// snapshot entirely — minimised windows and windows on other desktops are still listed by the sources).
class WindowTracker
{
public:
    /// Ids of windows that disappeared since the previous call.
    std::vector<std::uint64_t> update(const DesktopSnapshot &snapshot);

private:
    std::unordered_set<std::uint64_t> m_known;
};

} // namespace Snowfall::Linux
