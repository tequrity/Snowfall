// Talks to KWin over D-Bus: turn the effect on/off, apply settings, shake/clear snow.
#pragma once

#include <QString>

namespace Snowfall
{

class EffectControl
{
public:
    static constexpr const char *EffectId = "snowfall";
    /// Same effect under another id: lets a session that has an old version cached switch to new code.
    static constexpr const char *LiveEffectId = "snowfall_live";
    /// The id to control in this session (snowfall_live if KWin knows it, else snowfall).
    QString effectId() const;

    /// KWin knows the plugin (installed in a plugin path KWin scans).
    bool isAvailable() const;
    bool isLoaded() const;
    /// Load/unload now and remember the choice for the next login (kwinrc [Plugins]).
    bool setEnabled(bool enabled) const;
    /// Unload and load the effect again: picks up a newly installed version without a re-login.
    bool restart() const;
    /// Version of the running effect (from its stats), empty if not running.
    QString runningVersion() const;
    /// Ask the running effect to re-read snowfallrc.
    void reconfigure() const;
    void shakeAll() const;
    void clearAll() const;
    QString stats() const;
    /// Last D-Bus error, human readable (Ukrainian), empty if none.
    QString lastError() const
    {
        return m_error;
    }

private:
    mutable QString m_error;
};

} // namespace Snowfall
