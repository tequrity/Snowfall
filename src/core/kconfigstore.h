// SettingsStore on top of a KConfigGroup (Linux: ~/.config/snowfallrc, read by the KWin effect too).
#pragma once

#include "settingsstore.h"

#include <KConfigGroup>

namespace Snowfall
{

class KConfigStore : public SettingsStore
{
public:
    explicit KConfigStore(KConfigGroup group)
        : m_group(std::move(group))
    {
    }
    QVariant value(const QString &key, const QVariant &defaultValue) const override
    {
        return m_group.readEntry(key.toUtf8().constData(), defaultValue);
    }
    void setValue(const QString &key, const QVariant &value) override
    {
        m_group.writeEntry(key.toUtf8().constData(), value);
    }
    void sync() override
    {
        m_group.sync();
    }

private:
    KConfigGroup m_group;
};

} // namespace Snowfall
