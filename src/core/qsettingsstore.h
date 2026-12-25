// SettingsStore on top of QSettings (INI). The file looks like snowfallrc: a [General] group with the same keys.
#pragma once

#include "settingsstore.h"

#include <QSettings>

namespace Snowfall
{

class QSettingsStore : public SettingsStore
{
public:
    explicit QSettingsStore(const QString &iniPath)
        : m_settings(iniPath, QSettings::IniFormat)
    {
    }
    QVariant value(const QString &key, const QVariant &defaultValue) const override
    {
        const QVariant v = m_settings.value(key);
        if (!v.isValid()) {
            return defaultValue;
        }
        // INI stores text: convert back to the type of the default.
        QVariant converted = v;
        if (defaultValue.isValid() && converted.convert(defaultValue.metaType())) {
            return converted;
        }
        return defaultValue;
    }
    void setValue(const QString &key, const QVariant &value) override
    {
        m_settings.setValue(key, value);
    }
    void sync() override
    {
        m_settings.sync();
    }
    QString fileName() const
    {
        return m_settings.fileName();
    }

private:
    QSettings m_settings;
};

} // namespace Snowfall
