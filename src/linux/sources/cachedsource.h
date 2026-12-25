// Shared plumbing of every window source: a snapshot guarded by a mutex (written from the Qt event loop of the
// thread that called start(), read from any thread by the engine), and a coalescing timer so bursts of compositor
// events turn into at most one refresh per interval.
#pragma once

#include "windowsource.h"

#include <QMutex>
#include <QObject>
#include <QTimer>

namespace Snowfall::Linux
{

/// 64-bit FNV-1a of a string id (KWin's UUIDs, Hyprland's addresses): stable while the window exists.
std::uint64_t hashId(const QString &id);

class CachedSource : public QObject, public WindowSource
{
    Q_OBJECT
public:
    explicit CachedSource(QObject *parent = nullptr);
    DesktopSnapshot snapshot() const override;
    /// How many complete pictures were published (tests and `snowfall stats`).
    int generation() const;

Q_SIGNALS:
    /// Emitted (in the source's thread) after every publish().
    void changed();

protected:
    void publish(DesktopSnapshot snapshot);
    /// Ask for refresh() soon; calls within `intervalMs` collapse into one.
    void scheduleRefresh();
    void setRefreshInterval(int intervalMs);
    virtual void refresh()
    {
    }

private:
    mutable QMutex m_mutex;
    DesktopSnapshot m_snapshot;
    int m_generation = 0;
    QTimer m_coalesce;
};

} // namespace Snowfall::Linux
