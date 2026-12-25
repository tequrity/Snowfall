#include "cachedsource.h"

#include <QDateTime>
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
    , m_coalesce(this) // children, so moveToThread() takes the timers along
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

bool samePicture(const DesktopSnapshot &a, const DesktopSnapshot &b)
{
    if (a.valid != b.valid || a.bottomToTop.size() != b.bottomToTop.size() || a.screens.size() != b.screens.size()) {
        return false;
    }
    for (size_t i = 0; i < a.bottomToTop.size(); ++i) {
        const RawWindow &x = a.bottomToTop[i], &y = b.bottomToTop[i];
        if (x.id != y.id || !(x.rect == y.rect) || x.normal != y.normal || x.minimized != y.minimized
            || x.onCurrentDesktop != y.onCurrentDesktop || x.fullscreen != y.fullscreen || x.active != y.active
            || x.appId != y.appId || x.caption != y.caption) {
            return false;
        }
    }
    for (size_t i = 0; i < a.screens.size(); ++i) {
        if (!(a.screens[i].geometry == b.screens[i].geometry) || !(a.screens[i].available == b.screens[i].available)) {
            return false;
        }
    }
    return true;
}

AdaptivePoll::AdaptivePoll(QObject *parent)
    : QObject(parent)
    , m_timer(this)
{
    m_timer.setInterval(SlowMs);
    connect(&m_timer, &QTimer::timeout, this, &AdaptivePoll::due);
}

void AdaptivePoll::start()
{
    m_timer.start();
}

void AdaptivePoll::observed(bool changed)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (changed) {
        m_lastChange = now;
        m_timer.setInterval(FastMs);
    } else if (now - m_lastChange > CalmAfterMs) {
        m_timer.setInterval(SlowMs);
    }
}

bool CachedSource::publishIfChanged(DesktopSnapshot snapshot)
{
    {
        QMutexLocker lock(&m_mutex);
        if (samePicture(m_snapshot, snapshot)) {
            return false;
        }
    }
    publish(std::move(snapshot));
    return true;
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
