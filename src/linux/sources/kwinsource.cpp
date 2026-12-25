#include "kwinsource.h"

#include "shelljson.h"

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QStandardPaths>

namespace Snowfall::Linux
{

class KWinReceiver : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.tequrity.snowfall.Windows")
public:
    explicit KWinReceiver(KWinSource *source)
        : m_source(source)
    {
    }
public Q_SLOTS:
    Q_SCRIPTABLE void update(const QString &json)
    {
        m_source->receive(json);
    }

private:
    KWinSource *m_source;
};

namespace
{
constexpr int FirstReportTimeoutMs = 3000;
constexpr int WatchdogMs = 1000;
constexpr int SilenceMs = 3000; // three missed heartbeats

QDBusMessage scripting(const QString &method, const QVariantList &args = {})
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"),
                                                    QStringLiteral("org.kde.kwin.Scripting"), method);
    m.setArguments(args);
    return m;
}
} // namespace

KWinSource::KWinSource(QDBusConnection bus, QObject *parent)
    : CachedSource(parent)
    , m_bus(std::move(bus))
    , m_watchdog(this)
{
    // The script dies with KWin (`kwin_x11 --replace`, a crash, kwin_wayland restarted by its wrapper) or can be
    // unloaded behind our back. The script reports at least once a second; silence means: load it again.
    m_watchdog.setInterval(WatchdogMs);
    connect(&m_watchdog, &QTimer::timeout, this, [this] {
        if (m_sinceReport.isValid() && m_sinceReport.elapsed() < SilenceMs) {
            return;
        }
        if (!m_bus.interface()->isServiceRegistered(QStringLiteral("org.kde.KWin"))) {
            return; // KWin is away: the last picture stays until the next one comes up (the watcher sees it)
        }
        const QDBusReply<bool> loaded = m_bus.call(scripting(QStringLiteral("isScriptLoaded"), {QLatin1String(PluginName)}), QDBus::Block, 1000);
        if (!loaded.isValid() || !loaded.value()) {
            QString ignored;
            loadScript(&ignored);
        }
        m_sinceReport.restart(); // give the (re)loaded script time for its first report
    });
}

KWinSource::~KWinSource()
{
    stop();
}

QByteArray KWinSource::scriptSource()
{
    QFile f(QStringLiteral(":/snowfall/kwin-windows.js"));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void KWinSource::receive(const QString &json)
{
    m_sinceReport.restart();
    QString error;
    DesktopSnapshot snap = parseShellJson(json.toUtf8(), &error);
    if (snap.valid) {
        publish(std::move(snap));
    } else {
        m_lastError = error;
    }
}

bool KWinSource::start(QString *error)
{
    if (!m_bus.isConnected()) {
        *error = QStringLiteral("no D-Bus session bus");
        return false;
    }
    if (!m_bus.interface()->isServiceRegistered(QStringLiteral("org.kde.KWin"))) {
        *error = QStringLiteral("KWin is not on the session bus");
        return false;
    }
    m_receiver = std::make_unique<KWinReceiver>(this);
    if (!m_bus.registerObject(QStringLiteral("/Windows"), m_receiver.get(), QDBusConnection::ExportScriptableSlots)) {
        *error = QStringLiteral("cannot register /Windows on the session bus");
        return false;
    }
    if (!m_bus.registerService(QLatin1String(ServiceName))) {
        *error = QStringLiteral("%1 is already taken (another Snowfall running?)").arg(QLatin1String(ServiceName));
        m_bus.unregisterObject(QStringLiteral("/Windows"));
        return false;
    }
    m_serviceRegistered = true;

    // KWin reads the file itself; the built-in copy always matches this binary (an AppImage next to an old package).
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    m_scriptFile = std::make_unique<QTemporaryFile>((dir.isEmpty() ? QDir::tempPath() : dir)
                                                    + QLatin1String("/snowfall-kwin-windows-XXXXXX.js"));
    const QByteArray script = scriptSource();
    if (script.isEmpty() || !m_scriptFile->open() || m_scriptFile->write(script) != script.size() || !m_scriptFile->flush()) {
        *error = QStringLiteral("cannot write the KWin script to %1").arg(dir);
        stop();
        return false;
    }
    m_scriptFile->close();

    const int before = generation();
    if (!loadScript(error)) {
        stop();
        return false;
    }
    if (generation() == before) {
        QEventLoop loop;
        QTimer::singleShot(FirstReportTimeoutMs, &loop, &QEventLoop::quit);
        connect(this, &CachedSource::changed, &loop, &QEventLoop::quit);
        loop.exec();
    }
    if (generation() == before) {
        *error = QStringLiteral("the KWin script did not report within %1 ms%2").arg(FirstReportTimeoutMs)
                     .arg(m_lastError.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(m_lastError));
        stop();
        return false;
    }
    m_kwinWatcher = std::make_unique<QDBusServiceWatcher>(QStringLiteral("org.kde.KWin"), m_bus,
                                                          QDBusServiceWatcher::WatchForOwnerChange);
    connect(m_kwinWatcher.get(), &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &newOwner) {
                m_scriptLoaded = false; // it died with the old KWin
                if (!newOwner.isEmpty()) {
                    QString ignored;
                    loadScript(&ignored);
                    m_sinceReport.restart();
                }
            });
    m_watchdog.start();
    return true;
}

bool KWinSource::loadScript(QString *error)
{
    const QString plugin = QLatin1String(PluginName);
    const QDBusReply<bool> loaded = m_bus.call(scripting(QStringLiteral("isScriptLoaded"), {plugin}));
    if (loaded.isValid() && loaded.value()) { // left over from a crashed run, or a half-dead one
        m_bus.call(scripting(QStringLiteral("unloadScript"), {plugin}));
    }
    const QDBusReply<int> id = m_bus.call(scripting(QStringLiteral("loadScript"), {m_scriptFile->fileName(), plugin}));
    if (!id.isValid() || id.value() < 0) {
        *error = QStringLiteral("KWin refused the script: %1").arg(id.isValid() ? QStringLiteral("id %1").arg(id.value()) : id.error().message());
        return false;
    }
    m_scriptLoaded = true;
    m_bus.call(scripting(QStringLiteral("start"))); // runs every loaded, not yet running script
    return true;
}

void KWinSource::stop()
{
    m_watchdog.stop();
    m_kwinWatcher.reset();
    if (m_scriptLoaded) {
        m_bus.call(scripting(QStringLiteral("unloadScript"), {QLatin1String(PluginName)}));
        m_scriptLoaded = false;
    }
    if (m_serviceRegistered) {
        m_bus.unregisterService(QLatin1String(ServiceName));
        m_serviceRegistered = false;
    }
    if (m_receiver) {
        m_bus.unregisterObject(QStringLiteral("/Windows"));
        m_receiver.reset();
    }
    m_scriptFile.reset();
}

} // namespace Snowfall::Linux

#include "kwinsource.moc"
