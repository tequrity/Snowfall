// What the settings window, the CLI and the tray/panel button need from "the thing that draws the snow".
// Linux on Plasma with the effect: the KWin effect over D-Bus (EffectControl). Windows and other Linux desktops: the
// overlay engine in the tray process / `snowfall daemon` (in-process, or reached over a local socket from the CLI).
#pragma once

#include "i18n.h"

#include <QString>

#include <memory>

namespace Snowfall
{

class SnowBackend
{
public:
    /// What draws the snow (for `snowfall status --json`, the settings window and bug reports).
    struct EngineInfo {
        QString engine;       // "kwin-effect" | "overlay"; empty = not told (Windows)
        QString surface;      // overlay: "layershell" | "x11"; KWin: "kwin"; empty while not running
        QString windowSource; // overlay: "kwin", "sway", "hyprland", "gnome", "x11", "none"; KWin: "kwin"
    };

    virtual ~SnowBackend() = default;

    /// The snow engine is installed / reachable at all.
    virtual bool isAvailable() const = 0;
    /// Snow is falling right now.
    virtual bool isLoaded() const = 0;
    /// Start/stop now and remember the choice for the next start.
    virtual bool setEnabled(bool enabled) const = 0;
    /// Restart the engine (Linux: picks up a newly installed effect without a re-login).
    virtual bool restart() const = 0;
    /// Version of the running engine, empty if not running.
    virtual QString runningVersion() const = 0;
    /// Re-read the settings file.
    virtual void reconfigure() const = 0;
    virtual void shakeAll() const = 0;
    virtual void clearAll() const = 0;
    /// JSON statistics of the running engine, empty if not running.
    virtual QString stats() const = 0;
    /// Last error, human readable (Ukrainian), empty if none.
    virtual QString lastError() const = 0;
    /// Whether this platform supports drawing snow behind windows.
    virtual bool supportsBehindWindows() const
    {
        return true;
    }
    virtual EngineInfo engineInfo() const
    {
        return {};
    }
    /// What to tell the person when the engine cannot be found.
    virtual QString unavailableText() const
    {
        return I18n::tr("The effect was not found in KWin.");
    }
};

/// The backend of this platform.
std::unique_ptr<SnowBackend> createBackend();

} // namespace Snowfall
