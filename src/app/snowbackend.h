// What the settings window, the CLI and the tray/panel button need from "the thing that draws the snow".
// Linux: the KWin effect over D-Bus (EffectControl). Windows: the overlay engine in the tray process
// (in-process, or reached over a local socket from the CLI).
#pragma once

#include "i18n.h"

#include <QString>

#include <memory>

namespace Snowfall
{

class SnowBackend
{
public:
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
    /// What to tell the person when the engine cannot be found.
    virtual QString unavailableText() const
    {
        return I18n::tr("The effect was not found in KWin.");
    }
};

/// The backend of this platform.
std::unique_ptr<SnowBackend> createBackend();

} // namespace Snowfall
