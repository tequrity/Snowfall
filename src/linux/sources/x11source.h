// X11 window managers that speak EWMH (Xfce, Cinnamon, MATE, LXQt, Budgie, Plasma X11, i3, Openbox, …) through an own
// xcb connection to $DISPLAY. Property changes on the root and on every client, and configure events, schedule a
// coalesced rebuild; properties are cached until X reports them changed, a 1 s safety rebuild drops the cache.
// Coordinates are X11 device pixels (equal to logical pixels at scale 1; the engine divides by its scale).
#pragma once

#include "cachedsource.h"

#include <memory>

class QSocketNotifier;

namespace Snowfall::Linux
{

class XcbServer;

class X11Source : public CachedSource
{
    Q_OBJECT
public:
    /// `display` overrides $DISPLAY (tests).
    explicit X11Source(QString display = {}, QObject *parent = nullptr);
    ~X11Source() override;
    QString name() const override
    {
        return QStringLiteral("x11");
    }
    bool start(QString *error) override;
    bool knowsWindows() const override
    {
        return true;
    }

protected:
    void refresh() override;

private:
    void readEvents();

    QString m_display;
    std::unique_ptr<XcbServer> m_server;
    std::unique_ptr<QSocketNotifier> m_notifier;
    QTimer m_safety;
};

/// Whether this build can talk to X at all (xcb found at build time).
bool x11SupportBuiltIn();

} // namespace Snowfall::Linux
