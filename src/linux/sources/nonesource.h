// The fallback: only the screens (from Qt), no windows. Snow falls and lies on the ground.
#pragma once

#include "cachedsource.h"

namespace Snowfall::Linux
{

class NoneSource : public CachedSource
{
    Q_OBJECT
public:
    explicit NoneSource(QObject *parent = nullptr);
    QString name() const override
    {
        return QStringLiteral("none");
    }
    bool start(QString *error) override;
    bool knowsWindows() const override
    {
        return false;
    }

protected:
    void refresh() override;
};

} // namespace Snowfall::Linux
