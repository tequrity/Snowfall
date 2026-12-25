// Where the windows are on a Linux desktop that is not drawn by the KWin effect. Every desktop tells it differently
// (KWin scripting, Sway/Hyprland IPC, the GNOME Shell companion extension, X11 EWMH properties), so each one is a
// WindowSource; the overlay engine only ever sees a DesktopSnapshot.
//
// Coordinates: logical pixels, one global space for all screens (as KWin, Mutter and wlroots report them).
#pragma once

#include "simulation.h"

#include <QString>

#include <cstdint>
#include <memory>
#include <vector>

namespace Snowfall::Linux
{

struct RawWindow {
    std::uint64_t id = 0;    // stable while the window exists (X11 window id, KWin/Mutter internal id hashed, …)
    Rect rect;               // the visible frame including the title bar, without client-side shadows
    QString appId;           // app id / WM_CLASS, for diagnostics and the stats JSON
    QString caption;         // window title, for the stats JSON
    bool normal = true;      // an ordinary application window (not a panel, dock, menu, tooltip, notification, OSD)
    bool minimized = false;
    bool onCurrentDesktop = true; // on the shown virtual desktop / workspace
    bool fullscreen = false;
    bool active = false;     // has keyboard focus
};

struct RawScreen {
    Rect geometry;  // the whole output
    Rect available; // the output minus panels/docks/bars that reserve space (struts, layer-shell exclusive zones)
};

struct DesktopSnapshot {
    std::vector<RawWindow> bottomToTop; // stacking order
    std::vector<RawScreen> screens;
    bool valid = false;                 // false until the source has delivered its first complete picture
};

class WindowSource
{
public:
    virtual ~WindowSource() = default;
    /// Short name for diagnostics: "kwin", "sway", "hyprland", "gnome", "x11", "none".
    virtual QString name() const = 0;
    /// Connect / subscribe. False (and a human readable reason) if this source does not work here.
    virtual bool start(QString *error) = 0;
    /// The latest known picture. Cheap: called every frame from the engine's thread-safe side; sources update a
    /// cached snapshot from their own events (Qt event loop of the thread that called start()).
    virtual DesktopSnapshot snapshot() const = 0;
    /// Whether this source reports application windows at all ("none" only knows the screens: snow falls and lies
    /// on the ground, but not on windows).
    virtual bool knowsWindows() const = 0;
};

/// The best source for the running session: by XDG_CURRENT_DESKTOP / XDG_SESSION_TYPE / SWAYSOCK /
/// HYPRLAND_INSTANCE_SIGNATURE / DISPLAY, trying them in order and falling back to "none" (never returns null).
/// `log` receives one line per attempt (shown by `snowfall stats` and in the daemon's journal).
std::unique_ptr<WindowSource> detectWindowSource(QStringList *log = nullptr);

} // namespace Snowfall::Linux
