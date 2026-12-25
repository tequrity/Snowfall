// Talks to KWin over D-Bus: turn the effect on/off, apply settings, shake/clear snow.
#pragma once

#include "snowbackend.h"

#include <QString>

namespace Snowfall
{

class EffectControl : public SnowBackend
{
public:
    static constexpr const char *EffectId = "snowfall";
    /// Same effect under another id: lets a session that has an old version cached switch to new code.
    static constexpr const char *LiveEffectId = "snowfall_live";
    /// The id to control in this session (snowfall_live if KWin knows it, else snowfall).
    QString effectId() const;

    /// KWin knows the plugin (installed in a plugin path KWin scans).
    bool isAvailable() const override;
    bool isLoaded() const override;
    /// Load/unload now and remember the choice for the next login (kwinrc [Plugins]).
    bool setEnabled(bool enabled) const override;
    /// Unload and load the effect again: picks up a newly installed version without a re-login.
    bool restart() const override;
    /// Version of the running effect (from its stats), empty if not running.
    QString runningVersion() const override;
    /// KWin can load the installed effect (OpenGL compositing, built for this KWin version).
    bool isSupported() const;
    EngineInfo engineInfo() const override
    {
        return {QStringLiteral("kwin-effect"), QStringLiteral("kwin"), QStringLiteral("kwin")};
    }
    /// Ask the running effect to re-read snowfallrc.
    void reconfigure() const override;
    void shakeAll() const override;
    void clearAll() const override;
    QString stats() const override;
    /// Last D-Bus error, human readable (Ukrainian), empty if none.
    QString lastError() const override
    {
        return m_error;
    }

private:
    mutable QString m_error;
};

} // namespace Snowfall
