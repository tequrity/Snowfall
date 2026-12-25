#include "swaysource.h"

#include "swayparse.h"

#include <QJsonDocument>

#include <cstring>

namespace Snowfall::Linux
{

namespace
{
constexpr char Magic[] = "i3-ipc";
constexpr int MagicSize = 6;
constexpr int HeaderSize = MagicSize + 8;
constexpr int TimeoutMs = 500;
} // namespace

QByteArray I3Ipc::encode(quint32 type, const QByteArray &payload)
{
    QByteArray out(Magic, MagicSize);
    const quint32 len = quint32(payload.size());
    out.append(reinterpret_cast<const char *>(&len), 4);
    out.append(reinterpret_cast<const char *>(&type), 4);
    out.append(payload);
    return out;
}

bool I3Ipc::takeMessage(QByteArray &buffer, quint32 *type, QByteArray *payload)
{
    if (buffer.size() < HeaderSize) {
        return false;
    }
    if (std::memcmp(buffer.constData(), Magic, MagicSize) != 0) {
        buffer.clear();
        return false;
    }
    quint32 len = 0;
    std::memcpy(&len, buffer.constData() + MagicSize, 4);
    std::memcpy(type, buffer.constData() + MagicSize + 4, 4);
    if (buffer.size() < HeaderSize + qsizetype(len)) {
        return false;
    }
    *payload = buffer.mid(HeaderSize, len);
    buffer.remove(0, HeaderSize + len);
    return true;
}

SwaySource::SwaySource(QString socketPath, QObject *parent)
    : CachedSource(parent)
    , m_path(socketPath.isEmpty() ? qEnvironmentVariable("SWAYSOCK", qEnvironmentVariable("I3SOCK")) : socketPath)
    , m_requests(this)
    , m_events(this)
    , m_poll(this)
    , m_reconnect(this)
{
    connect(&m_poll, &AdaptivePoll::due, this, &SwaySource::refresh);
    connect(&m_events, &QLocalSocket::readyRead, this, [this] {
        m_eventBuffer += m_events.readAll();
        quint32 type = 0;
        QByteArray payload;
        while (I3Ipc::takeMessage(m_eventBuffer, &type, &payload)) {
            scheduleRefresh(); // the subscribe reply and every event alike: re-read the whole picture
        }
    });
    // i3 restarts in place (`i3-msg restart`) on the same socket, and sway may drop a client: reconnect, keeping the
    // last picture meanwhile (the windows did not move because the IPC went away).
    m_reconnect.setSingleShot(true);
    connect(&m_reconnect, &QTimer::timeout, this, [this] {
        QString ignored;
        if (connectSockets(&ignored)) {
            m_reconnectMs = ReconnectFirstMs;
            refresh();
            m_poll.start();
        } else {
            m_reconnectMs = std::min(m_reconnectMs * 2, ReconnectMaxMs);
            m_reconnect.start(m_reconnectMs);
        }
    });
    auto lost = [this] {
        const bool connected = m_requests.state() == QLocalSocket::ConnectedState
            && m_events.state() == QLocalSocket::ConnectedState;
        if (m_started && !connected && !m_reconnect.isActive()) {
            m_poll.stop();
            m_reconnect.start(m_reconnectMs);
        }
    };
    connect(&m_requests, &QLocalSocket::disconnected, this, lost, Qt::QueuedConnection);
    connect(&m_events, &QLocalSocket::disconnected, this, lost, Qt::QueuedConnection);
}

bool SwaySource::connectSockets(QString *error)
{
    m_requests.abort();
    m_events.abort();
    m_eventBuffer.clear();
    m_requests.connectToServer(m_path);
    if (!m_requests.waitForConnected(TimeoutMs)) {
        *error = QStringLiteral("cannot connect to %1: %2").arg(m_path, m_requests.errorString());
        return false;
    }
    m_events.connectToServer(m_path);
    if (!m_events.waitForConnected(TimeoutMs)) {
        *error = QStringLiteral("cannot connect to %1: %2").arg(m_path, m_events.errorString());
        m_requests.abort();
        return false;
    }
    m_events.write(I3Ipc::encode(I3Ipc::Subscribe, R"(["window","workspace","output"])"));
    return true;
}

bool SwaySource::start(QString *error)
{
    if (m_path.isEmpty()) {
        *error = QStringLiteral("SWAYSOCK is not set");
        return false;
    }
    if (!connectSockets(error)) {
        return false;
    }
    refresh();
    if (!snapshot().valid) {
        *error = QStringLiteral("sway did not answer get_tree / get_outputs");
        m_requests.abort();
        m_events.abort();
        return false;
    }
    m_started = true;
    m_poll.start();
    return true;
}

std::optional<QByteArray> SwaySource::request(quint32 type, const QByteArray &payload)
{
    if (m_requests.state() != QLocalSocket::ConnectedState) {
        return std::nullopt;
    }
    m_requests.write(I3Ipc::encode(type, payload));
    m_requests.waitForBytesWritten(TimeoutMs);
    QByteArray buffer;
    quint32 replyType = 0;
    QByteArray reply;
    while (!I3Ipc::takeMessage(buffer, &replyType, &reply)) {
        if (!m_requests.bytesAvailable() && !m_requests.waitForReadyRead(TimeoutMs)) {
            return std::nullopt;
        }
        buffer += m_requests.readAll();
    }
    return reply;
}

void SwaySource::refresh()
{
    const auto tree = request(I3Ipc::GetTree);
    const auto workspaces = request(I3Ipc::GetWorkspaces);
    const auto outputs = request(I3Ipc::GetOutputs);
    if (!tree || !workspaces || !outputs) {
        return; // keep the last picture; sway may be restarting
    }
    DesktopSnapshot snap = parseSway(QJsonDocument::fromJson(*tree).object(), QJsonDocument::fromJson(*workspaces).array(),
                                     QJsonDocument::fromJson(*outputs).array());
    if (snap.valid) { // a garbled answer keeps the last picture
        m_poll.observed(publishIfChanged(std::move(snap)));
    }
}

} // namespace Snowfall::Linux
