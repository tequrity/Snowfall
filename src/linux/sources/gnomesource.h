// GNOME Shell (Wayland or X11) through the companion extension in gnome-extension/snowfall@tequrity.github.io:
// org.tequrity.snowfall.Gnome /org/tequrity/snowfall/Gnome GetWindows() → JSON, WindowsChanged(s) signal.
// Without the running extension the source is unavailable (on Wayland a freshly installed extension is found by
// GNOME Shell only after the next login). While the extension's bus name has no owner (disabled, the shell
// restarting) the picture is dropped; a new owner is asked at once.
#pragma once

#include "cachedsource.h"

#include <QDBusConnection>
#include <QDBusServiceWatcher>

#include <functional>
#include <memory>

namespace Snowfall::Linux
{

class GnomeSource : public CachedSource
{
    Q_OBJECT
public:
    static constexpr const char *ServiceName = "org.tequrity.snowfall.Gnome";
    static constexpr const char *ObjectPath = "/org/tequrity/snowfall/Gnome";
    static constexpr const char *Interface = "org.tequrity.snowfall.Gnome";

    explicit GnomeSource(QDBusConnection bus = QDBusConnection::sessionBus(), QObject *parent = nullptr);
    QString name() const override
    {
        return QStringLiteral("gnome");
    }
    bool start(QString *error) override;
    bool knowsWindows() const override
    {
        return true;
    }

private Q_SLOTS:
    void onWindowsChanged(const QString &json);

protected:
    void refresh() override;

private:
    QDBusConnection m_bus;
    std::unique_ptr<QDBusServiceWatcher> m_watcher;
};

inline constexpr const char *GnomeExtensionUuid = "snowfall@tequrity.github.io";

/// Runs a program and returns its exit code (-1 if it could not start); output = stdout.
using CommandRunner = std::function<int(const QString &program, const QStringList &args, QString *output)>;

/// Copies the built-in extension into `dataHome`/gnome-shell/extensions/<uuid>/ and enables it
/// (`gnome-extensions enable`, falling back to editing org.gnome.shell enabled-extensions with gsettings).
/// False with a reason if the files could not be written, enabling failed, or GNOME has user extensions switched off.
bool installGnomeExtension(const QString &dataHome, const CommandRunner &run, QString *error);

/// installGnomeExtension() for the current user: $XDG_DATA_HOME (or ~/.local/share), real programs via QProcess.
bool installGnomeExtensionForUser(QString *error);

} // namespace Snowfall::Linux
