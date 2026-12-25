#include "effectcontrol.h"
#include "i18n.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDBusReply>
#include <QRegularExpression>

namespace Snowfall
{

namespace
{
const QString Service = QStringLiteral("org.kde.KWin");

QDBusInterface effects()
{
    return QDBusInterface(Service, QStringLiteral("/Effects"), QStringLiteral("org.kde.kwin.Effects"), QDBusConnection::sessionBus());
}

QDBusInterface snowfall()
{
    return QDBusInterface(Service, QStringLiteral("/Snowfall"), QStringLiteral("org.tequrity.Snowfall"), QDBusConnection::sessionBus());
}

const QString PersistentId = QString::fromLatin1(EffectControl::EffectId);
const QString LiveId = QString::fromLatin1(EffectControl::LiveEffectId);

// In KWin 6 listOfEffects / loadedEffects are D-Bus *properties* of org.kde.kwin.Effects, not methods.
QStringList effectsProperty(const QString &name, QString *error)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(Service, QStringLiteral("/Effects"), QStringLiteral("org.freedesktop.DBus.Properties"),
                                                      QStringLiteral("Get"));
    msg << QStringLiteral("org.kde.kwin.Effects") << name;
    QDBusReply<QDBusVariant> reply = QDBusConnection::sessionBus().call(msg);
    if (!reply.isValid()) {
        if (error) {
            *error = I18n::tr("KWin does not respond: %1").arg(reply.error().message());
        }
        return {};
    }
    return reply.value().variant().toStringList();
}
} // namespace

QString EffectControl::effectId() const
{
    // KWin keeps a plugin it has loaded once under its id for the whole session, so a session that once ran an
    // old version can only switch to new code under another id. The bridge plugin "snowfall_live" (see
    // docs/operations.md) is used when KWin knows it; otherwise the normal id.
    const QStringList loaded = effectsProperty(QStringLiteral("loadedEffects"), nullptr);
    if (loaded.contains(LiveId)) {
        return LiveId;
    }
    if (loaded.contains(PersistentId)) {
        return PersistentId;
    }
    return effectsProperty(QStringLiteral("listOfEffects"), nullptr).contains(LiveId) ? LiveId : PersistentId;
}

bool EffectControl::isAvailable() const
{
    m_error.clear();
    const QStringList all = effectsProperty(QStringLiteral("listOfEffects"), &m_error);
    return all.contains(PersistentId) || all.contains(LiveId);
}

bool EffectControl::isLoaded() const
{
    const QString Id = effectId();
    auto iface = effects();
    QDBusReply<bool> reply = iface.call(QStringLiteral("isEffectLoaded"), Id);
    if (!reply.isValid()) {
        m_error = I18n::tr("KWin does not respond: %1").arg(reply.error().message());
        return false;
    }
    m_error.clear();
    return reply.value();
}

bool EffectControl::setEnabled(bool enabled) const
{
    // Persist first so the choice survives a re-login even if loading fails now.
    KSharedConfig::Ptr kwinrc = KSharedConfig::openConfig(QStringLiteral("kwinrc"), KConfig::NoGlobals);
    KConfigGroup plugins = kwinrc->group(QStringLiteral("Plugins"));
    plugins.writeEntry(QStringLiteral("%1Enabled").arg(PersistentId), enabled);
    kwinrc->sync();

    const QString Id = effectId();
    auto iface = effects();
    if (enabled) {
        QDBusReply<bool> reply = iface.call(QStringLiteral("loadEffect"), Id);
        if (!reply.isValid()) {
            m_error = I18n::tr("KWin does not respond: %1").arg(reply.error().message());
            return false;
        }
        if (!reply.value() && !isLoaded()) {
            m_error = I18n::tr("KWin could not load the effect. If it was just installed into your home folder, log out and back in.");
            return false;
        }
    } else {
        iface.call(QStringLiteral("unloadEffect"), Id);
    }
    m_error.clear();
    return isLoaded() == enabled;
}

bool EffectControl::restart() const
{
    const QString Id = effectId();
    auto iface = effects();
    iface.call(QStringLiteral("unloadEffect"), Id);
    QDBusReply<bool> reply = iface.call(QStringLiteral("loadEffect"), Id);
    if (!reply.isValid()) {
        m_error = I18n::tr("KWin does not respond: %1").arg(reply.error().message());
        return false;
    }
    if (!isLoaded()) {
        m_error = I18n::tr("KWin could not load the effect after the restart.");
        return false;
    }
    m_error.clear();
    return true;
}

QString EffectControl::runningVersion() const
{
    const QString json = stats();
    static const QRegularExpression re(QStringLiteral("\"version\":\"([^\"]+)\""));
    const auto m = re.match(json);
    return m.hasMatch() ? m.captured(1) : QString();
}

void EffectControl::reconfigure() const
{
    const QString Id = effectId();
    auto iface = effects();
    iface.call(QDBus::NoBlock, QStringLiteral("reconfigureEffect"), Id);
}

void EffectControl::shakeAll() const
{
    auto iface = snowfall();
    iface.call(QDBus::NoBlock, QStringLiteral("shakeAll"));
}

void EffectControl::clearAll() const
{
    auto iface = snowfall();
    iface.call(QDBus::NoBlock, QStringLiteral("clearAll"));
}

QString EffectControl::stats() const
{
    auto iface = snowfall();
    QDBusReply<QString> reply = iface.call(QStringLiteral("stats"));
    return reply.isValid() ? reply.value() : QString();
}

bool EffectControl::isSupported() const
{
    auto iface = effects();
    QDBusReply<bool> reply = iface.call(QStringLiteral("isEffectSupported"), effectId());
    return reply.isValid() && reply.value();
}

} // namespace Snowfall
