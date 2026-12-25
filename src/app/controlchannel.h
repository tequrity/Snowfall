// Command channel between `snowfall <command>` and the running Snowfall process that draws the snow (Windows: the
// tray app; Linux without the KWin effect: `snowfall daemon`). One request per connection: a command word and a newline; the answer is one line of JSON.
#pragma once

#include "snowbackend.h"

#include <QJsonObject>
#include <QLocalServer>
#include <QObject>

#include <functional>
#include <memory>

namespace Snowfall
{

/// Per-user name of the channel (a named pipe on Windows, a socket in the runtime dir elsewhere).
QString controlChannelName();

/// Serves commands for a backend living in this process.
class ControlServer : public QObject
{
    Q_OBJECT
public:
    struct Hooks {
        std::function<void()> showSettings; // "settings"
        std::function<void()> quit;         // "quit"
    };
    ControlServer(SnowBackend &target, Hooks hooks, QObject *parent = nullptr);
    /// False if another process already serves this name (or the name cannot be used).
    bool listen(const QString &name);
    /// The answer to one command, as sent over the channel (exposed for tests).
    QByteArray handle(const QByteArray &command);

private:
    SnowBackend &m_target;
    Hooks m_hooks;
    QLocalServer m_server;
};

/// SnowBackend that talks to the running process over the channel.
class ChannelBackend : public SnowBackend
{
public:
    struct Hooks {
        /// Start the process that serves the channel (and wait until it does). Used by `on`/`restart`.
        std::function<bool(QString *error)> launch;
        /// Remember on/off for the next start while the process is not running.
        std::function<void(bool enabled)> remember;
    };
    ChannelBackend(QString name, Hooks hooks);

    bool isAvailable() const override;
    bool isLoaded() const override;
    bool setEnabled(bool enabled) const override;
    bool restart() const override;
    QString runningVersion() const override;
    void reconfigure() const override;
    void shakeAll() const override;
    void clearAll() const override;
    QString stats() const override;
    QString lastError() const override
    {
        return m_error;
    }
    bool supportsBehindWindows() const override
    {
        return false;
    }
    QString unavailableText() const override;
    EngineInfo engineInfo() const override;
    /// Ask the running process to open its settings window / to exit. False if it is not running.
    bool showSettings() const;
    bool quit() const;
    /// Whether the process serving the channel runs at all.
    bool isServing() const;

private:
    /// Sends a command; returns the JSON answer or an empty object if nobody serves the channel.
    QJsonObject send(const QByteArray &command, bool *served = nullptr) const;
    bool ensureServing() const;
    QString m_name;
    Hooks m_hooks;
    mutable QString m_error;
};

} // namespace Snowfall
