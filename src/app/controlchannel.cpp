#include "controlchannel.h"
#include "i18n.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QRegularExpression>

namespace Snowfall
{

namespace
{
constexpr int TimeoutMs = 3000;
// Turning the snow on (or restarting it) builds a GL surface per screen; with several screens on a slow or software
// GPU that takes seconds, and the answer comes only after it. A short wait reported a healthy start as "does not
// respond".
constexpr int StartTimeoutMs = 20000;
} // namespace

QString controlChannelName()
{
#ifndef Q_OS_WIN
    // A socket in the private runtime dir, one per graphical session (display), so that a daemon of another
    // session (a nested test compositor, a second login) never answers for this one.
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!runtime.isEmpty() && QFileInfo(runtime).isDir()) {
        QString session = qEnvironmentVariable("WAYLAND_DISPLAY");
        if (session.isEmpty()) {
            session = qEnvironmentVariable("DISPLAY");
        }
        session.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_.-]")), QStringLiteral("_"));
        const QString path = runtime + QStringLiteral("/snowfall-") + (session.isEmpty() ? QStringLiteral("default") : session);
        if (QFile::encodeName(path).size() < 100) { // sockaddr_un::sun_path holds 108 bytes
            return path;
        }
    }
#endif
    QString user = qEnvironmentVariable("USERNAME");
    if (user.isEmpty()) {
        user = qEnvironmentVariable("USER");
    }
    return QStringLiteral("snowfall-") + user;
}

// ---- server -------------------------------------------------------------------------------------------------

ControlServer::ControlServer(SnowBackend &target, Hooks hooks, QObject *parent)
    : QObject(parent)
    , m_target(target)
    , m_hooks(std::move(hooks))
{
    m_server.setSocketOptions(QLocalServer::UserAccessOption); // only this user's programs may talk to it
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *socket = m_server.nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QLocalSocket::readyRead, socket, [this, socket] {
                if (!socket->canReadLine()) {
                    return;
                }
                const QByteArray reply = handle(socket->readLine().trimmed());
                socket->write(reply + '\n');
                socket->flush();
                socket->disconnectFromServer();
            });
        }
    });
}

bool ControlServer::listen(const QString &name)
{
    QLocalSocket probe;
    probe.connectToServer(name);
    if (probe.waitForConnected(500)) {
        return false; // another instance answers
    }
    QLocalServer::removeServer(name); // a stale socket file left by a crash (Unix)
    return m_server.listen(name);
}

QByteArray ControlServer::handle(const QByteArray &command)
{
    QJsonObject o;
    bool ok = true;
    if (command == "status") {
        // filled below
    } else if (command == "on" || command == "off") {
        ok = m_target.setEnabled(command == "on");
    } else if (command == "restart") {
        ok = m_target.restart();
    } else if (command == "reconfigure") {
        m_target.reconfigure();
    } else if (command == "shake") {
        m_target.shakeAll();
    } else if (command == "clear") {
        m_target.clearAll();
    } else if (command == "stats") {
        o.insert(QStringLiteral("stats"), m_target.stats());
    } else if (command == "settings" && m_hooks.showSettings) {
        m_hooks.showSettings();
    } else if (command == "quit" && m_hooks.quit) {
        m_hooks.quit();
    } else {
        ok = false;
        o.insert(QStringLiteral("error"), I18n::tr("Unknown command: %1").arg(QString::fromUtf8(command)));
    }
    if (!ok && !o.contains(QStringLiteral("error"))) {
        o.insert(QStringLiteral("error"), m_target.lastError());
    }
    const bool snowing = m_target.isLoaded();
    const SnowBackend::EngineInfo engine = m_target.engineInfo();
    if (!engine.engine.isEmpty()) {
        o.insert(QStringLiteral("engine"), engine.engine);
        o.insert(QStringLiteral("surface"), engine.surface);
        o.insert(QStringLiteral("windowSource"), engine.windowSource);
    }
    o.insert(QStringLiteral("ok"), ok);
    o.insert(QStringLiteral("snowing"), snowing);
    o.insert(QStringLiteral("version"), QStringLiteral(SNOWFALL_VERSION));
    if (!snowing && !m_target.lastError().isEmpty() && !o.contains(QStringLiteral("error"))) {
        o.insert(QStringLiteral("problem"), m_target.lastError()); // why the snow could not start
    }
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

// ---- client -------------------------------------------------------------------------------------------------

ChannelBackend::ChannelBackend(QString name, Hooks hooks)
    : m_name(std::move(name))
    , m_hooks(std::move(hooks))
{
}

QJsonObject ChannelBackend::send(const QByteArray &command, bool *served) const
{
    if (served) {
        *served = false;
    }
    QLocalSocket socket;
    socket.connectToServer(m_name);
    if (!socket.waitForConnected(TimeoutMs)) {
        return {};
    }
    socket.write(command + '\n');
    socket.flush();
    QByteArray line;
    const bool starts = command == "on" || command == "restart";
    while (!line.endsWith('\n')) {
        if (!socket.bytesAvailable() && !socket.waitForReadyRead(starts ? StartTimeoutMs : TimeoutMs)) {
            break;
        }
        line += socket.readAll();
    }
    const QJsonObject o = QJsonDocument::fromJson(line).object();
    if (o.isEmpty()) {
        m_error = I18n::tr("Snowfall does not respond. Restart it: snowfall quit, then snowfall on.");
        return {};
    }
    if (served) {
        *served = true;
    }
    m_error = o.value(QStringLiteral("ok")).toBool(true) ? QString() : o.value(QStringLiteral("error")).toString();
    return o;
}

bool ChannelBackend::isServing() const
{
    QLocalSocket socket;
    socket.connectToServer(m_name);
    return socket.waitForConnected(500);
}

bool ChannelBackend::ensureServing() const
{
    if (isServing()) {
        return true;
    }
    if (!m_hooks.launch) {
        m_error = I18n::tr("Snowfall is not running.");
        return false;
    }
    QString error;
    if (!m_hooks.launch(&error)) {
        m_error = error.isEmpty() ? I18n::tr("Could not start Snowfall.") : error;
        return false;
    }
    return true;
}

bool ChannelBackend::isAvailable() const
{
    return true; // the snow engine is part of this program
}

bool ChannelBackend::isLoaded() const
{
    m_error.clear();
    const QJsonObject o = send("status");
    return o.value(QStringLiteral("snowing")).toBool();
}

bool ChannelBackend::setEnabled(bool enabled) const
{
    m_error.clear();
    if (!enabled && !isServing()) {
        if (m_hooks.remember) {
            m_hooks.remember(false);
        }
        return true; // nothing is running: just remember it
    }
    if (enabled) {
        if (m_hooks.remember) {
            m_hooks.remember(true); // so that a freshly launched process starts snowing by itself
        }
        if (!ensureServing()) {
            return false;
        }
    }
    bool served = false;
    const QJsonObject o = send(enabled ? "on" : "off", &served);
    return served && o.value(QStringLiteral("ok")).toBool();
}

bool ChannelBackend::restart() const
{
    m_error.clear();
    if (!isServing()) {
        return setEnabled(true);
    }
    bool served = false;
    const QJsonObject o = send("restart", &served);
    return served && o.value(QStringLiteral("ok")).toBool();
}

QString ChannelBackend::runningVersion() const
{
    const QJsonObject o = send("status");
    return o.value(QStringLiteral("snowing")).toBool() ? o.value(QStringLiteral("version")).toString() : QString();
}

void ChannelBackend::reconfigure() const
{
    send("reconfigure");
}

void ChannelBackend::shakeAll() const
{
    send("shake");
}

void ChannelBackend::clearAll() const
{
    send("clear");
}

QString ChannelBackend::stats() const
{
    return send("stats").value(QStringLiteral("stats")).toString();
}

SnowBackend::EngineInfo ChannelBackend::engineInfo() const
{
    bool served = false;
    const QJsonObject o = send("status", &served);
    EngineInfo info;
    info.engine = QStringLiteral("overlay"); // the process at the other end always draws the snow itself
    if (served) {
        info.surface = o.value(QStringLiteral("surface")).toString();
        info.windowSource = o.value(QStringLiteral("windowSource")).toString();
    }
    return info;
}

QString ChannelBackend::unavailableText() const
{
    return I18n::tr("Snowfall is not running.");
}

bool ChannelBackend::showSettings() const
{
    bool served = false;
    send("settings", &served);
    return served;
}

bool ChannelBackend::quit() const
{
    bool served = false;
    send("quit", &served);
    return served;
}

} // namespace Snowfall
