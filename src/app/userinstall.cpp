#include "userinstall.h"
#include "autostart.h"
#include "i18n.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>

namespace Snowfall
{

namespace
{
QString home()
{
    return QDir::homePath();
}

QString dataHome()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
}

QString configHome()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
}

const QString EnvBegin = QStringLiteral("# >>> snowfall (added by Snowfall, remove with: snowfall uninstall-user) >>>");
const QString EnvEnd = QStringLiteral("# <<< snowfall <<<");

bool copyFile(const QString &from, const QString &to, QString *error)
{
    QDir().mkpath(QFileInfo(to).absolutePath());
    QFile::remove(to);
    if (!QFile::copy(from, to)) {
        *error = I18n::tr("Could not copy %1 → %2").arg(from, to);
        return false;
    }
    return true;
}

// Copies a directory tree, returning the list of created files.
bool copyTree(const QString &from, const QString &to, QStringList *created, QString *error)
{
    QDirIterator it(from, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString src = it.next();
        const QString dst = to + src.mid(from.size());
        if (!copyFile(src, dst, error)) {
            return false;
        }
        created->append(dst);
    }
    return true;
}
} // namespace

bool UserInstall::isPortable()
{
    return !qEnvironmentVariableIsEmpty("APPIMAGE") || !qEnvironmentVariableIsEmpty("APPDIR");
}

QString UserInstall::bundleDir()
{
    return qEnvironmentVariable("APPDIR");
}

QString UserInstall::pluginDir()
{
    return home() + QStringLiteral("/.local/lib/qt6/plugins");
}

QString UserInstall::pluginTarget()
{
    return pluginDir() + QStringLiteral("/kwin/effects/plugins/snowfall.so");
}

QString UserInstall::plasmoidTarget()
{
    return dataHome() + QStringLiteral("/plasma/plasmoids/org.tequrity.snowfall");
}

QString UserInstall::desktopTarget()
{
    return dataHome() + QStringLiteral("/applications/org.tequrity.snowfall.desktop");
}

QString UserInstall::envScript()
{
    return configHome() + QStringLiteral("/plasma-workspace/env/snowfall.sh");
}

QString UserInstall::binLink()
{
    return home() + QStringLiteral("/.local/bin/snowfall");
}

QString UserInstall::manifestPath()
{
    return dataHome() + QStringLiteral("/snowfall/install-manifest");
}

QStringList UserInstall::plan() const
{
    return {
        I18n::tr("KWin effect: %1").arg(pluginTarget()),
        I18n::tr("Panel button: %1").arg(plasmoidTarget()),
        I18n::tr("Application menu entry: %1").arg(desktopTarget()),
        I18n::tr("snowfall command: %1 → this AppImage").arg(binLink()),
        I18n::tr("Effect path for KWin (works from the next login): %1").arg(envScript()),
        I18n::tr("List of installed files (for removal): %1").arg(manifestPath()),
    };
}

bool UserInstall::isInstalled() const
{
    return QFileInfo::exists(manifestPath()) && QFileInfo::exists(pluginTarget());
}

QString UserInstall::installedVersion() const
{
    for (const QString &line : readManifest()) {
        if (line.startsWith(QStringLiteral("#version "))) {
            return line.mid(9);
        }
    }
    return {};
}

QStringList UserInstall::readManifest() const
{
    QFile f(manifestPath());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

bool UserInstall::writeManifest(const QStringList &files, QString *error) const
{
    QDir().mkpath(QFileInfo(manifestPath()).absolutePath());
    QSaveFile f(manifestPath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        *error = I18n::tr("Could not write %1").arg(manifestPath());
        return false;
    }
    QTextStream out(&f);
    out << "#version " << SNOWFALL_VERSION << '\n';
    for (const QString &file : files) {
        out << file << '\n';
    }
    out.flush();
    return f.commit();
}

bool UserInstall::install(QString *error)
{
    const QString appdir = bundleDir();
    if (appdir.isEmpty()) {
        *error = I18n::tr("Installing into the home folder is only available from the AppImage.");
        return false;
    }
    // A home-folder copy comes first in KWin's plugin path and would shadow the .deb (and its updates) for good.
    if (QFile::exists(QStringLiteral("/usr/lib/x86_64-linux-gnu/qt6/plugins/kwin/effects/plugins/snowfall.so"))) {
        *error = I18n::tr("Snowfall is already installed as a .deb package. A copy in the home folder would hide it and its updates — update with the package (sudo apt install ./snowfall_….deb).");
        return false;
    }
    // Update over an older version: remove what the old one created first (data and settings stay).
    if (isInstalled()) {
        QString ignored;
        uninstall(&ignored);
    }
    QStringList created;
    auto rollback = [&created]() {
        for (const QString &f : created) {
            QFile::remove(f);
        }
    };

    // Loader plugin + versioned implementation (kwin/effects/plugins/snowfall.so, kwin/effects/snowfall/*.so).
    if (!copyTree(appdir + QStringLiteral("/usr/lib/qt6/plugins/kwin/effects"), pluginDir() + QStringLiteral("/kwin/effects"), &created,
                  error)) {
        rollback();
        return false;
    }

    if (!copyTree(appdir + QStringLiteral("/usr/share/plasma/plasmoids/org.tequrity.snowfall"), plasmoidTarget(), &created, error)) {
        rollback();
        return false;
    }

    const QString appimage = qEnvironmentVariable("APPIMAGE");
    const QString exec = appimage.isEmpty() ? binLink() : appimage;
    {
        QDir().mkpath(QFileInfo(desktopTarget()).absolutePath());
        QSaveFile f(desktopTarget());
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            *error = I18n::tr("Could not write %1").arg(desktopTarget());
            rollback();
            return false;
        }
        QFile tmpl(appdir + QStringLiteral("/org.tequrity.snowfall.desktop"));
        tmpl.open(QIODevice::ReadOnly | QIODevice::Text);
        QString text = QString::fromUtf8(tmpl.readAll());
        text.replace(QRegularExpression(QStringLiteral("^Exec=.*$"), QRegularExpression::MultilineOption),
                     QStringLiteral("Exec=\"%1\"").arg(exec));
        f.write(text.toUtf8());
        if (!f.commit()) {
            *error = I18n::tr("Could not write %1").arg(desktopTarget());
            rollback();
            return false;
        }
        created << desktopTarget();
    }

    if (!appimage.isEmpty()) {
        QDir().mkpath(QFileInfo(binLink()).absolutePath());
        if (QFileInfo(binLink()).isSymLink() || !QFileInfo::exists(binLink())) {
            QFile::remove(binLink());
            if (QFile::link(appimage, binLink())) {
                created << binLink();
            }
        }
    }

    {
        QDir().mkpath(QFileInfo(envScript()).absolutePath());
        QSaveFile f(envScript());
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            *error = I18n::tr("Could not write %1").arg(envScript());
            rollback();
            return false;
        }
        QTextStream out(&f);
        out << EnvBegin << '\n'
            << "# Lets KWin find the Snowfall effect installed in the home folder.\n"
            << "case \":${QT_PLUGIN_PATH}:\" in *\":" << pluginDir() << ":\"*) ;; *)\n"
            << "  export QT_PLUGIN_PATH=\"" << pluginDir() << "${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}\" ;;\n"
            << "esac\n"
            << EnvEnd << '\n';
        out.flush();
        if (!f.commit()) {
            *error = I18n::tr("Could not write %1").arg(envScript());
            rollback();
            return false;
        }
        created << envScript();
    }

    if (!writeManifest(created, error)) {
        rollback();
        return false;
    }
    // "Start at login" names the AppImage file it was switched on from; an update replaces that file under the new
    // version's name, so point the entry at this one (the person's choice stays as it was).
    if (Autostart::isEnabled()) {
        Autostart::setEnabled(true);
    }
    return true;
}

bool UserInstall::uninstall(QString *error)
{
    const QStringList lines = readManifest();
    if (lines.isEmpty()) {
        *error = I18n::tr("Snowfall is not installed in the home folder.");
        return false;
    }
    for (const QString &line : lines) {
        if (line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        // Only files under the user's home that we created are removed.
        if (!line.startsWith(home() + QLatin1Char('/'))) {
            continue;
        }
        QFile::remove(line);
    }
    QDir(plasmoidTarget()).removeRecursively();
    QFile::remove(manifestPath());
    return true;
}

} // namespace Snowfall
