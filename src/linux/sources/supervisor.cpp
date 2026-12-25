#include "supervisor.h"

#include "detect.h"
#include "nonesource.h"

#include <algorithm>

namespace Snowfall::Linux
{

SourceSupervisor::SourceSupervisor(QProcessEnvironment env, Factory make, QObject *parent)
    : QObject(parent)
    , m_env(std::move(env))
    , m_make(make ? std::move(make) : Factory(makeWindowSource))
    , m_timer(this)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &SourceSupervisor::retry);
}

SourceSupervisor::~SourceSupervisor()
{
    m_timer.stop();
    std::lock_guard lock(m_mutex);
    m_source.reset();
    m_retired.clear();
}

void SourceSupervisor::setRetryIntervals(int firstMs, int maxMs)
{
    m_firstMs = std::max(1, firstMs);
    m_maxMs = std::max(m_firstMs, maxMs);
}

std::shared_ptr<WindowSource> SourceSupervisor::source() const
{
    std::lock_guard lock(m_mutex);
    return m_source;
}

QStringList SourceSupervisor::log() const
{
    std::lock_guard lock(m_mutex);
    return m_log;
}

bool SourceSupervisor::retrying() const
{
    return m_timer.isActive();
}

void SourceSupervisor::note(const QString &name, const QString &line)
{
    // A source that keeps failing for the same reason is logged once, not every few seconds for hours.
    if (m_lastReason.value(name) == line) {
        return;
    }
    m_lastReason.insert(name, line);
    std::lock_guard lock(m_mutex);
    m_log << line;
}

void SourceSupervisor::start()
{
    QStringList log;
    std::shared_ptr<WindowSource> found(detectWindowSource(m_env, m_make, &log));
    for (const QString &line : std::as_const(log)) {
        note(line.section(QLatin1Char(':'), 0, 0), line);
    }
    {
        std::lock_guard lock(m_mutex);
        m_source = found;
    }
    m_better = windowSourceOrder(m_env);
    m_better.removeAll(QStringLiteral("none"));
    if (found->name() == QLatin1String("none") && !m_better.isEmpty()) {
        m_attempts = 0;
        m_timer.start(m_firstMs);
    }
    Q_EMIT sourceChanged();
}

void SourceSupervisor::retry()
{
    ++m_attempts;
    for (const QString &name : std::as_const(m_better)) {
        std::unique_ptr<WindowSource> candidate = m_make(name);
        if (!candidate) {
            continue;
        }
        QString error;
        if (!candidate->start(&error)) {
            note(QStringLiteral("window source ") + name,
                 QStringLiteral("window source %1: %2").arg(name, error.isEmpty() ? QStringLiteral("failed") : error));
            continue;
        }
        note(QStringLiteral("window source ") + name,
             QStringLiteral("window source %1: started (retry %2)").arg(name).arg(m_attempts));
        {
            std::lock_guard lock(m_mutex);
            m_retired.push_back(std::move(m_source)); // may still be read by the engine this very frame
            m_source = std::shared_ptr<WindowSource>(std::move(candidate));
        }
        Q_EMIT sourceChanged();
        return;
    }
    const qint64 next = qint64(m_firstMs) << std::min(m_attempts, 20);
    m_timer.start(int(std::min<qint64>(next, m_maxMs)));
}

} // namespace Snowfall::Linux
