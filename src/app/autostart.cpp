#include "autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QRegularExpression>
#include <QStandardPaths>

namespace Snowfall::Autostart
{

#ifdef Q_OS_WIN
namespace
{
const QString RunKey = QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run");
const QString RunValue = QStringLiteral("Snowfall"); // the installer writes the same value
} // namespace

QString command()
{
    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + QStringLiteral("/snowfall.exe"));
    return QStringLiteral("\"%1\" --background").arg(exe);
}

bool isEnabled()
{
    return QSettings(RunKey, QSettings::NativeFormat).contains(RunValue);
}

void setEnabled(bool on)
{
    QSettings run(RunKey, QSettings::NativeFormat);
    if (on) {
        run.setValue(RunValue, command());
    } else {
        run.remove(RunValue);
    }
}
#else
namespace
{
QString entryPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/org.tequrity.snowfall.desktop");
}

// The program to run: the AppImage itself when running from one (its mount point changes every start).
QString program()
{
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    return appImage.isEmpty() ? QCoreApplication::applicationFilePath() : appImage;
}

// Desktop Entry Exec quoting: arguments with special characters go in double quotes, \ " ` $ escaped.
QString quoted(QString arg)
{
    if (!arg.contains(QRegularExpression(QStringLiteral("[\\s\"'\\\\`$<>~|&;*?#()]")))) {
        return arg;
    }
    for (const char *c : {"\\", "\"", "`", "$"}) {
        arg.replace(QLatin1String(c), QLatin1String("\\") + QLatin1String(c));
    }
    return QLatin1Char('"') + arg + QLatin1Char('"');
}
} // namespace

QString command()
{
    return quoted(program()) + QStringLiteral(" daemon --background");
}

bool isEnabled()
{
    QFile f(entryPath());
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray text = f.readAll();
    return !text.contains("\nHidden=true") && !text.contains("X-GNOME-Autostart-enabled=false");
}

void setEnabled(bool on)
{
    const QString path = entryPath();
    if (!on) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return;
    }
    const QString entry = QStringLiteral(
                              "[Desktop Entry]\n"
                              "Type=Application\n"
                              "Name=Snowfall\n"
                              "Comment=Snow on the desktop\n"
                              "Exec=%1\n"
                              "Icon=org.tequrity.snowfall\n"
                              "Terminal=false\n"
                              "NoDisplay=true\n"
                              "X-GNOME-Autostart-enabled=true\n"
                              "X-KDE-autostart-phase=2\n")
                              .arg(command());
    f.write(entry.toUtf8());
    f.commit();
}
#endif

} // namespace Snowfall::Autostart
