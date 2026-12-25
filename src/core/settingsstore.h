// Where settings live: a flat key/value store. Linux: snowfallrc via KConfig (shared with the KWin effect);
// Windows: an INI file via QSettings. Settings::load/save only talk to this interface.
#pragma once

#include <QString>
#include <QVariant>

namespace Snowfall
{

class SettingsStore
{
public:
    virtual ~SettingsStore() = default;
    virtual QVariant value(const QString &key, const QVariant &defaultValue) const = 0;
    virtual void setValue(const QString &key, const QVariant &value) = 0;
    /// Write pending changes to disk.
    virtual void sync()
    {
    }
};

} // namespace Snowfall
