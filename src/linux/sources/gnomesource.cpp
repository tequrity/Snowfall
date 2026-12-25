#include "gnomesource.h"

#include "shelljson.h"

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace Snowfall::Linux
{

GnomeSource::GnomeSource(QDBusConnection bus, QObject *parent)
    : CachedSource(parent)
    , m_bus(std::move(bus))
{
}

bool GnomeSource::start(QString *error)
{
    if (!m_bus.isConnected()) {
        *error = QStringLiteral("no D-Bus session bus");
        return false;
    }
    if (!m_bus.interface()->isServiceRegistered(QLatin1String(ServiceName))) {
        *error = QStringLiteral("the Snowfall GNOME Shell extension is not running (not installed or enabled yet; "
                                "on Wayland a new extension starts after the next login)");
        return false;
    }
    m_bus.connect(QLatin1String(ServiceName), QLatin1String(ObjectPath), QLatin1String(Interface),
                  QStringLiteral("WindowsChanged"), this, SLOT(onWindowsChanged(QString)));
    refresh();
    if (!snapshot().valid) {
        *error = QStringLiteral("the GNOME Shell extension did not answer GetWindows()");
        m_bus.disconnect(QLatin1String(ServiceName), QLatin1String(ObjectPath), QLatin1String(Interface),
                         QStringLiteral("WindowsChanged"), this, SLOT(onWindowsChanged(QString)));
        return false;
    }
    // The extension goes away when it is disabled, when GNOME Shell restarts (X11: Alt+F2 r) or crashes, and comes
    // back with a new owner. While it is away the windows can move unseen: drop the picture (the engine falls back
    // to the screens, snow on the ground only) instead of keeping drifts on stale frames. When it is back, ask again:
    // the extension only sends WindowsChanged on the next change.
    m_watcher = std::make_unique<QDBusServiceWatcher>(QLatin1String(ServiceName), m_bus, QDBusServiceWatcher::WatchForOwnerChange);
    connect(m_watcher.get(), &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &newOwner) {
                if (newOwner.isEmpty()) {
                    publish(DesktopSnapshot{});
                } else {
                    refresh();
                }
            });
    return true;
}

void GnomeSource::refresh()
{
    const QDBusMessage call = QDBusMessage::createMethodCall(QLatin1String(ServiceName), QLatin1String(ObjectPath),
                                                             QLatin1String(Interface), QStringLiteral("GetWindows"));
    const QDBusReply<QString> reply = m_bus.call(call, QDBus::Block, 1000);
    if (reply.isValid()) {
        onWindowsChanged(reply.value());
    }
}

void GnomeSource::onWindowsChanged(const QString &json)
{
    DesktopSnapshot snap = parseShellJson(json.toUtf8());
    if (snap.valid) {
        publish(std::move(snap));
    }
}

namespace
{
QString extensionResourceDir()
{
    return QStringLiteral(":/snowfall/gnome-extension/") + QLatin1String(GnomeExtensionUuid);
}

// "['a@b', 'c@d']" / "@as []" → list
QStringList parseStringArray(const QString &gvariant)
{
    QStringList out;
    static const QRegularExpression item(QStringLiteral("'([^']*)'"));
    for (auto it = item.globalMatch(gvariant); it.hasNext();) {
        out << it.next().captured(1);
    }
    return out;
}

QString toStringArray(const QStringList &list)
{
    QStringList quoted;
    for (const QString &s : list) {
        quoted << QLatin1Char('\'') + s + QLatin1Char('\'');
    }
    return QLatin1Char('[') + quoted.join(QLatin1String(", ")) + QLatin1Char(']');
}
} // namespace

bool installGnomeExtension(const QString &dataHome, const CommandRunner &run, QString *error)
{
    const QString uuid = QLatin1String(GnomeExtensionUuid);
    const QString target = dataHome + QLatin1String("/gnome-shell/extensions/") + uuid;
    if (!QDir().mkpath(target)) {
        *error = QStringLiteral("cannot create %1").arg(target);
        return false;
    }
    int copied = 0;
    for (QDirIterator it(extensionResourceDir(), QDir::Files); it.hasNext();) {
        const QString from = it.next();
        const QString to = target + QLatin1Char('/') + it.fileName();
        QFile in(from);
        QFile out(to);
        if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly | QIODevice::Truncate)
            || out.write(in.readAll()) < 0) {
            *error = QStringLiteral("cannot write %1").arg(to);
            return false;
        }
        out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
        ++copied;
    }
    if (copied == 0) {
        *error = QStringLiteral("the extension is not built into this program");
        return false;
    }

    QString output;
    if (run(QStringLiteral("gnome-extensions"), {QStringLiteral("enable"), uuid}, &output) != 0) {
        // Not known to the running shell yet (Wayland: until the next login): enable it for the next start.
        const QString schema = QStringLiteral("org.gnome.shell");
        if (run(QStringLiteral("gsettings"), {QStringLiteral("get"), schema, QStringLiteral("enabled-extensions")}, &output) != 0) {
            *error = QStringLiteral("cannot enable the extension: neither gnome-extensions nor gsettings work");
            return false;
        }
        QStringList enabled = parseStringArray(output);
        if (!enabled.contains(uuid)) {
            enabled << uuid;
            if (run(QStringLiteral("gsettings"), {QStringLiteral("set"), schema, QStringLiteral("enabled-extensions"), toStringArray(enabled)}, &output) != 0) {
                *error = QStringLiteral("cannot add the extension to org.gnome.shell enabled-extensions");
                return false;
            }
        }
    }
    if (run(QStringLiteral("gsettings"), {QStringLiteral("get"), QStringLiteral("org.gnome.shell"), QStringLiteral("disable-user-extensions")}, &output) == 0
        && output.trimmed() == QLatin1String("true")) {
        *error = QStringLiteral("installed, but GNOME has user extensions switched off (turn them on in the Extensions app)");
        return false;
    }
    return true;
}

bool installGnomeExtensionForUser(QString *error)
{
    const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return installGnomeExtension(dataHome, [](const QString &program, const QStringList &args, QString *output) {
        QProcess p;
        p.start(program, args);
        if (!p.waitForStarted(3000)) {
            return -1;
        }
        p.waitForFinished(10000);
        if (output) {
            *output = QString::fromUtf8(p.readAllStandardOutput());
        }
        return p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    }, error);
}

} // namespace Snowfall::Linux
