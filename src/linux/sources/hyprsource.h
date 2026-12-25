// Hyprland through its IPC sockets in $XDG_RUNTIME_DIR/hypr/$HYPRLAND_INSTANCE_SIGNATURE/ (/tmp/hypr/… before
// 0.40): .socket.sock answers one request per connection (j/clients, j/monitors, j/activewindow), .socket2.sock
// streams "event>>data" lines. Events schedule a coalesced refresh; an adaptive poll (30 Hz while
// the picture changes, 4 Hz when it is still) catches dragged windows, which Hyprland does not announce.
#pragma once

#include "cachedsource.h"

#include <QLocalSocket>

#include <optional>

namespace Snowfall::Linux
{

class HyprlandSource : public CachedSource
{
    Q_OBJECT
public:
    /// `socketDir` overrides the directory with .socket.sock / .socket2.sock (tests).
    explicit HyprlandSource(QString socketDir = {}, QObject *parent = nullptr);
    QString name() const override
    {
        return QStringLiteral("hyprland");
    }
    bool start(QString *error) override;
    bool knowsWindows() const override
    {
        return true;
    }
    /// True for events that can change geometry, stacking, focus, workspaces or monitors (not title changes).
    static bool isRelevantEvent(const QByteArray &line);

protected:
    void refresh() override;

private:
    std::optional<QByteArray> request(const QByteArray &command);

    QString m_dir;
    QLocalSocket m_events;
    QByteArray m_eventBuffer;
    AdaptivePoll m_poll;
};

} // namespace Snowfall::Linux
