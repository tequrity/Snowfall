// Keeps the engine on the best window source while the session comes up. Detection runs once at start; if it had to
// settle for "none" although the session names a better source (KWin, GNOME, Sway, …), that source is usually just
// not ready yet: autostart at login races the compositor's D-Bus service, the GNOME extension or the IPC socket. The
// supervisor then tries the better candidates again with a growing interval and switches over as soon as one starts.
// Sources that are running already handle their compositor restarting by themselves (docs/dev/window-sources.md).
//
// Lives on the thread that runs the sources (an event loop is needed for the retry timer); source() and log() may be
// called from any thread.
#pragma once

#include "windowsource.h"

#include <QHash>
#include <QObject>
#include <QProcessEnvironment>
#include <QStringList>
#include <QTimer>

#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace Snowfall::Linux
{

class SourceSupervisor : public QObject
{
    Q_OBJECT
public:
    using Factory = std::function<std::unique_ptr<WindowSource>(const QString &)>;
    static constexpr int FirstRetryMs = 1000, MaxRetryMs = 10000;

    explicit SourceSupervisor(QProcessEnvironment env = QProcessEnvironment::systemEnvironment(), Factory make = {},
                              QObject *parent = nullptr);
    ~SourceSupervisor() override;

    /// Detects and starts a source; keeps retrying in the background while that is "none" and a better one exists.
    void start();
    /// The source in use (never null after start()).
    std::shared_ptr<WindowSource> source() const;
    /// One line per attempt that changed something (a new reason, a start), oldest first.
    QStringList log() const;
    /// Whether better sources are still being retried.
    bool retrying() const;
    /// Retry intervals: the first wait, doubled after every miss up to `maxMs` (tests use short ones).
    void setRetryIntervals(int firstMs, int maxMs);

Q_SIGNALS:
    /// Emitted in the supervisor's thread when source() changed.
    void sourceChanged();

private:
    void retry();
    void note(const QString &name, const QString &line);

    QProcessEnvironment m_env;
    Factory m_make;
    QStringList m_better; // the candidates before "none", best first
    QTimer m_timer;
    int m_firstMs = FirstRetryMs, m_maxMs = MaxRetryMs;
    int m_attempts = 0;
    QHash<QString, QString> m_lastReason;
    mutable std::mutex m_mutex;
    std::shared_ptr<WindowSource> m_source;
    std::vector<std::shared_ptr<WindowSource>> m_retired; // replaced sources, destroyed on this thread with us
    QStringList m_log;
};

} // namespace Snowfall::Linux
