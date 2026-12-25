#include "settingsfile.h"

#include "settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>

#ifdef Q_OS_WIN
#include "qsettingsstore.h"
#else
#include "kconfigstore.h"
#include <KSharedConfig>
#include <QStandardPaths>
#endif

namespace Snowfall
{

bool isPortableInstall()
{
#ifdef Q_OS_WIN
    return QFile::exists(QCoreApplication::applicationDirPath() + QStringLiteral("/portable"));
#else
    return false;
#endif
}

#ifdef Q_OS_WIN
static QString iniPath()
{
    if (isPortableInstall()) {
        return QCoreApplication::applicationDirPath() + QStringLiteral("/data/snowfall.ini");
    }
    QString base = qEnvironmentVariable("APPDATA");
    if (base.isEmpty()) {
        base = QDir::homePath() + QStringLiteral("/AppData/Roaming");
    }
    return base + QStringLiteral("/Snowfall/snowfall.ini");
}
#endif

std::unique_ptr<SettingsStore> openSettingsStore()
{
#ifdef Q_OS_WIN
    const QString path = iniPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    return std::make_unique<QSettingsStore>(path);
#else
    KSharedConfig::Ptr config = KSharedConfig::openConfig(configFileName(), KConfig::SimpleConfig);
    config->reparseConfiguration();
    return std::make_unique<KConfigStore>(config->group(configGroupName()));
#endif
}

QString settingsLocation()
{
#ifdef Q_OS_WIN
    return QDir::toNativeSeparators(iniPath());
#else
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1Char('/') + configFileName();
#endif
}

} // namespace Snowfall
