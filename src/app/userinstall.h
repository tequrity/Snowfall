// Portable (AppImage) mode: install the effect for the current user only, without root.
// Every file created is recorded in a manifest so `uninstall` removes exactly what we added.
#pragma once

#include <QString>
#include <QStringList>

namespace Snowfall
{

class UserInstall
{
public:
    /// Running from an AppImage (or another relocatable bundle that sets APPDIR).
    static bool isPortable();
    /// Root of the bundle (APPDIR), empty when not portable.
    static QString bundleDir();

    /// Human-readable list of what install() will do (shown before asking for consent).
    QStringList plan() const;
    bool isInstalled() const;
    /// Installed version (from the manifest), empty if not installed.
    QString installedVersion() const;

    bool install(QString *error);
    bool uninstall(QString *error);

    // Paths (public for tests and the plan text)
    static QString pluginTarget();
    static QString pluginDir();
    static QString plasmoidTarget();
    static QString desktopTarget();
    static QString envScript();
    static QString binLink();
    static QString manifestPath();

private:
    bool writeManifest(const QStringList &files, QString *error) const;
    QStringList readManifest() const;
};

} // namespace Snowfall
