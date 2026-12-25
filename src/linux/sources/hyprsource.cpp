#include "hyprsource.h"

#include "hyprparse.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>

namespace Snowfall::Linux
{

namespace
{
constexpr int TimeoutMs = 500;

QString defaultDir()
{
    const QString sig = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (sig.isEmpty()) {
        return {};
    }
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    const QString modern = runtime + QLatin1String("/hypr/") + sig;
    if (!runtime.isEmpty() && QFileInfo::exists(modern + QLatin1String("/.socket.sock"))) {
        return modern;
    }
    return QLatin1String("/tmp/hypr/") + sig; // Hyprland before 0.40
}
} // namespace

HyprlandSource::HyprlandSource(QString socketDir, QObject *parent)
    : CachedSource(parent)
    , m_dir(socketDir.isEmpty() ? defaultDir() : socketDir)
    , m_events(this)
    , m_poll(this)
{
    connect(&m_poll, &AdaptivePoll::due, this, &HyprlandSource::refresh);
}

bool HyprlandSource::isRelevantEvent(const QByteArray &line)
{
    const QByteArray name = line.left(line.indexOf(">>"));
    return !name.isEmpty() && !name.startsWith("windowtitle") && name != "activelayout" && name != "submap"
        && name != "screencast" && name != "bell";
}

bool HyprlandSource::start(QString *error)
{
    if (m_dir.isEmpty()) {
        *error = QStringLiteral("HYPRLAND_INSTANCE_SIGNATURE is not set");
        return false;
    }
    m_events.connectToServer(m_dir + QLatin1String("/.socket2.sock"));
    if (!m_events.waitForConnected(TimeoutMs)) {
        *error = QStringLiteral("cannot connect to %1/.socket2.sock: %2").arg(m_dir, m_events.errorString());
        return false;
    }
    connect(&m_events, &QLocalSocket::readyRead, this, [this] {
        m_eventBuffer += m_events.readAll();
        qsizetype nl;
        while ((nl = m_eventBuffer.indexOf('\n')) >= 0) {
            const QByteArray line = m_eventBuffer.left(nl);
            m_eventBuffer.remove(0, nl + 1);
            if (isRelevantEvent(line)) {
                scheduleRefresh();
            }
        }
    });
    refresh();
    if (!snapshot().valid) {
        *error = QStringLiteral("Hyprland did not answer j/clients / j/monitors in %1").arg(m_dir);
        return false;
    }
    m_poll.start();
    return true;
}

std::optional<QByteArray> HyprlandSource::request(const QByteArray &command)
{
    QLocalSocket s;
    s.connectToServer(m_dir + QLatin1String("/.socket.sock"));
    if (!s.waitForConnected(TimeoutMs)) {
        return std::nullopt;
    }
    s.write(command);
    s.waitForBytesWritten(TimeoutMs);
    QByteArray reply;
    while (s.state() == QLocalSocket::ConnectedState && s.waitForReadyRead(TimeoutMs)) {
        reply += s.readAll();
    }
    reply += s.readAll();
    if (reply.isEmpty()) {
        return std::nullopt; // hung up without an answer (Hyprland restarting, or the socket is stale)
    }
    return reply;
}

void HyprlandSource::refresh()
{
    const auto clients = request("j/clients");
    const auto monitors = request("j/monitors");
    const auto active = request("j/activewindow");
    if (!clients || !monitors) {
        return;
    }
    DesktopSnapshot snap = parseHyprland(QJsonDocument::fromJson(*clients).array(), QJsonDocument::fromJson(*monitors).array(),
                                         QJsonDocument::fromJson(active.value_or(QByteArray())).object());
    if (snap.valid) { // a garbled answer keeps the last picture
        m_poll.observed(publishIfChanged(std::move(snap)));
    }
}

} // namespace Snowfall::Linux
