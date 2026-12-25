// Sway (and i3) through the IPC socket in $SWAYSOCK ($I3SOCK for i3): one connection for requests, one subscribed
// to window / workspace / output events. Events schedule a coalesced refresh; an adaptive poll (30 Hz while the
// picture changes, 4 Hz when it is still) catches what sway does not announce (a floating window being dragged).
// Dropped connections (i3 restarting in place on the same socket) are re-established with a growing interval.
#pragma once

#include "cachedsource.h"

#include <QByteArray>
#include <QLocalSocket>

#include <QTimer>

#include <optional>

namespace Snowfall::Linux
{

/// The i3-ipc wire format: "i3-ipc" + uint32 length + uint32 type (native byte order) + payload.
namespace I3Ipc
{
enum Type : quint32 { GetWorkspaces = 1, Subscribe = 2, GetOutputs = 3, GetTree = 4 };
QByteArray encode(quint32 type, const QByteArray &payload);
/// Takes one complete message off the front of `buffer` (false while incomplete). A corrupt buffer is cleared.
bool takeMessage(QByteArray &buffer, quint32 *type, QByteArray *payload);
} // namespace I3Ipc

class SwaySource : public CachedSource
{
    Q_OBJECT
public:
    explicit SwaySource(QString socketPath = {}, QObject *parent = nullptr);
    QString name() const override
    {
        return QStringLiteral("sway");
    }
    bool start(QString *error) override;
    bool knowsWindows() const override
    {
        return true;
    }

protected:
    void refresh() override;

private:
    static constexpr int ReconnectFirstMs = 250, ReconnectMaxMs = 4000;
    bool connectSockets(QString *error);
    std::optional<QByteArray> request(quint32 type, const QByteArray &payload = {});

    QString m_path;
    QLocalSocket m_requests;
    QLocalSocket m_events;
    QByteArray m_eventBuffer;
    AdaptivePoll m_poll;
    QTimer m_reconnect;
    int m_reconnectMs = ReconnectFirstMs;
    bool m_started = false;
};

} // namespace Snowfall::Linux
