// Any KWin (Plasma 5.27 / 6.x, Wayland or X11) without the Snowfall effect: a KWin script (kwin-windows.js, built in
// as a resource) is loaded through org.kde.KWin /Scripting and pushes the window list to a D-Bus object this source
// registers (org.tequrity.snowfall.Windows /Windows update(s json)). The script is unloaded again by the destructor.
#pragma once

#include "cachedsource.h"

#include <QDBusConnection>
#include <QTemporaryFile>

#include <memory>

namespace Snowfall::Linux
{

class KWinReceiver;

class KWinSource : public CachedSource
{
    Q_OBJECT
public:
    static constexpr const char *ServiceName = "org.tequrity.snowfall.Windows";
    static constexpr const char *PluginName = "snowfall-windows";

    explicit KWinSource(QDBusConnection bus = QDBusConnection::sessionBus(), QObject *parent = nullptr);
    ~KWinSource() override;
    QString name() const override
    {
        return QStringLiteral("kwin");
    }
    bool start(QString *error) override;
    bool knowsWindows() const override
    {
        return true;
    }
    /// The script text built into the library.
    static QByteArray scriptSource();

    /// Called by the D-Bus receiver with the script's JSON.
    void receive(const QString &json);

private:
    void stop();

    QDBusConnection m_bus;
    std::unique_ptr<KWinReceiver> m_receiver;
    std::unique_ptr<QTemporaryFile> m_scriptFile;
    bool m_serviceRegistered = false;
    bool m_scriptLoaded = false;
    QString m_lastError;
};

} // namespace Snowfall::Linux
