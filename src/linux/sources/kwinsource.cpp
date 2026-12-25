#include "kwinsource.h"

#include "shelljson.h"

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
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
{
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

    const QString plugin = QLatin1String(PluginName);
    const QDBusReply<bool> loaded = m_bus.call(scripting(QStringLiteral("isScriptLoaded"), {plugin}));
    if (loaded.isValid() && loaded.value()) { // left over from a crashed run
        m_bus.call(scripting(QStringLiteral("unloadScript"), {plugin}));
    }
    const QDBusReply<int> id = m_bus.call(scripting(QStringLiteral("loadScript"), {m_scriptFile->fileName(), plugin}));
    if (!id.isValid() || id.value() < 0) {
        *error = QStringLiteral("KWin refused the script: %1").arg(id.isValid() ? QStringLiteral("id %1").arg(id.value()) : id.error().message());
        stop();
        return false;
    }
    m_scriptLoaded = true;
    const int before = generation();
    m_bus.call(scripting(QStringLiteral("start"))); // runs every loaded, not yet running script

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
    return true;
}

void KWinSource::stop()
{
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
