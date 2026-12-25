#include "cachedsource.h"

#include <QMutexLocker>

namespace Snowfall::Linux
{

std::uint64_t hashId(const QString &id)
{
    std::uint64_t h = 1469598103934665603ULL;
    for (const QChar c : id) {
        h ^= std::uint64_t(c.unicode());
        h *= 1099511628211ULL;
    }
    return h;
}

CachedSource::CachedSource(QObject *parent)
    : QObject(parent)
{
    m_coalesce.setSingleShot(true);
    m_coalesce.setInterval(33); // ~30 refreshes per second while windows move
    connect(&m_coalesce, &QTimer::timeout, this, [this] { refresh(); });
}

DesktopSnapshot CachedSource::snapshot() const
{
    QMutexLocker lock(&m_mutex);
    return m_snapshot;
}

int CachedSource::generation() const
{
    QMutexLocker lock(&m_mutex);
    return m_generation;
}

void CachedSource::publish(DesktopSnapshot snapshot)
{
    {
        QMutexLocker lock(&m_mutex);
        m_snapshot = std::move(snapshot);
        ++m_generation;
    }
    Q_EMIT changed();
}

void CachedSource::scheduleRefresh()
{
    if (!m_coalesce.isActive()) {
        m_coalesce.start();
    }
}

void CachedSource::setRefreshInterval(int intervalMs)
{
    m_coalesce.setInterval(intervalMs);
}

} // namespace Snowfall::Linux
