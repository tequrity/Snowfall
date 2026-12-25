#include "updater.h"

#include "i18n.h"
#include "language.h"
#include "settingsfile.h"
#include "settingsstore.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace Snowfall
{

namespace Update
{

QUrl latestReleaseUrl()
{
    const QString custom = qEnvironmentVariable("SNOWFALL_UPDATE_URL");
    return QUrl(custom.isEmpty() ? QStringLiteral("https://api.github.com/repos/tequrity/Snowfall/releases/latest") : custom);
}

int compareVersions(const QString &a, const QString &b)
{
    auto parts = [](QString v) {
        if (v.startsWith(QLatin1Char('v')) || v.startsWith(QLatin1Char('V'))) {
            v.remove(0, 1);
        }
        QList<int> out;
        for (const QString &p : v.split(QLatin1Char('.'))) {
            static const QRegularExpression digits(QStringLiteral("^\\d+"));
            const auto m = digits.match(p);
            out << (m.hasMatch() ? m.captured().toInt() : 0);
        }
        return out;
    };
    const QList<int> x = parts(a), y = parts(b);
    for (qsizetype i = 0; i < std::max(x.size(), y.size()); ++i) {
        const int p = x.value(i), q = y.value(i);
        if (p != q) {
            return p < q ? -1 : 1;
        }
    }
    return 0;
}

InstallKind installKind()
{
#ifdef Q_OS_WIN
    return isPortableInstall() ? InstallKind::WindowsPortable : InstallKind::WindowsInstaller;
#else
    if (!qEnvironmentVariable("APPIMAGE").isEmpty()) {
        return InstallKind::LinuxAppImage;
    }
    if (QCoreApplication::applicationFilePath().startsWith(QLatin1String("/usr/"))) {
        return InstallKind::LinuxDeb;
    }
    return InstallKind::Other;
#endif
}

QString packageName(InstallKind kind, const QString &version)
{
    switch (kind) {
    case InstallKind::WindowsInstaller:
        return QStringLiteral("Snowfall-%1-windows-setup.exe").arg(version);
    case InstallKind::LinuxDeb:
        return QStringLiteral("snowfall_%1_amd64.deb").arg(version);
    default:
        return QString();
    }
}

std::optional<ReleaseInfo> parseLatest(const QByteArray &json, InstallKind kind)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    if (o.isEmpty() || o.value(QStringLiteral("draft")).toBool() || o.value(QStringLiteral("prerelease")).toBool()) {
        return std::nullopt;
    }
    ReleaseInfo r;
    r.version = o.value(QStringLiteral("tag_name")).toString();
    if (r.version.startsWith(QLatin1Char('v'))) {
        r.version.remove(0, 1);
    }
    static const QRegularExpression semver(QStringLiteral("^\\d+\\.\\d+\\.\\d+$"));
    if (!semver.match(r.version).hasMatch()) {
        return std::nullopt;
    }
    r.page = QUrl(o.value(QStringLiteral("html_url")).toString());
    const QString wanted = packageName(kind, r.version);
    QUrl package, sums;
    for (const QJsonValue &v : o.value(QStringLiteral("assets")).toArray()) {
        const QJsonObject a = v.toObject();
        const QString name = a.value(QStringLiteral("name")).toString();
        const QUrl url(a.value(QStringLiteral("browser_download_url")).toString());
        if (name == QLatin1String("SHA256SUMS")) {
            sums = url;
        } else if (!wanted.isEmpty() && name == wanted) {
            package = url;
        }
    }
    // A package is only offered with its checksum; otherwise "Update" opens the page.
    if (package.isValid() && sums.isValid()) {
        r.package = package;
        r.packageName = wanted;
        r.checksums = sums;
    }
    return r;
}

bool verifySha256(const QString &file, const QByteArray &sums, const QString &name)
{
    QByteArray expected;
    for (const QByteArray &line : sums.split('\n')) {
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() == 2 && (f[1] == name.toUtf8() || f[1] == '*' + name.toUtf8())) {
            expected = f[0].toLower();
        }
    }
    QFile f(file);
    if (expected.size() != 64 || !f.open(QIODevice::ReadOnly)) {
        return false;
    }
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData(&f);
    return h.result().toHex() == expected;
}

bool dueForDailyCheck()
{
    auto store = openSettingsStore();
    const QDateTime last = QDateTime::fromString(store->value(QStringLiteral("LastUpdateCheck"), QString()).toString(), Qt::ISODate);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (last.isValid() && last.secsTo(now) < 24 * 3600 && last <= now) {
        return false;
    }
    store->setValue(QStringLiteral("LastUpdateCheck"), now.toString(Qt::ISODate));
    store->sync();
    return true;
}

} // namespace Update

namespace
{
QNetworkRequest request(const QUrl &url)
{
    QNetworkRequest r(url);
    r.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Snowfall/%1").arg(QStringLiteral(SNOWFALL_VERSION)));
    r.setRawHeader("Accept", "application/vnd.github+json");
    r.setTransferTimeout(60000);
    return r;
}
} // namespace

Updater::Updater(QObject *parent)
    : QObject(parent)
    , m_net(new QNetworkAccessManager(this))
{
}

void Updater::check()
{
    if (m_busy) {
        return;
    }
    m_busy = true;
    QNetworkReply *reply = m_net->get(request(Update::latestReleaseUrl()));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_busy = false;
        if (reply->error() != QNetworkReply::NoError) {
            Q_EMIT failed(I18n::tr("Could not check for updates: %1").arg(reply->errorString()));
            return;
        }
        const auto release = Update::parseLatest(reply->readAll(), Update::installKind());
        if (!release) {
            Q_EMIT failed(I18n::tr("Could not check for updates: unexpected answer from GitHub."));
        } else if (Update::compareVersions(release->version, QStringLiteral(SNOWFALL_VERSION)) > 0) {
            Q_EMIT available(*release);
        } else {
            Q_EMIT upToDate();
        }
    });
}

void Updater::download(const QUrl &url, const QString &path, const std::function<void(bool)> &done)
{
    QNetworkReply *reply = m_net->get(request(url));
    auto *file = new QFile(path, reply);
    if (!file->open(QIODevice::WriteOnly)) {
        reply->abort();
        done(false);
        return;
    }
    connect(reply, &QNetworkReply::readyRead, file, [reply, file] { file->write(reply->readAll()); });
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        if (total > 0) {
            Q_EMIT progress(int(got * 100 / total));
        }
    });
    connect(reply, &QNetworkReply::finished, this, [reply, file, done] {
        file->write(reply->readAll());
        file->close();
        reply->deleteLater();
        done(reply->error() == QNetworkReply::NoError);
    });
}

void Updater::install(const ReleaseInfo &release)
{
    if (m_busy) {
        return;
    }
    if (!release.package.isValid()) {
        QDesktopServices::openUrl(release.page.isValid() ? release.page : QUrl(QStringLiteral("https://github.com/tequrity/Snowfall/releases/latest")));
        return;
    }
    m_busy = true;
    const QString dir = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QStringLiteral("snowfall-update"));
    QDir(dir).removeRecursively();
    QDir().mkpath(dir);
    const QString file = dir + QLatin1Char('/') + release.packageName;
    const QString sums = dir + QStringLiteral("/SHA256SUMS");
    auto fail = [this](const QString &error) {
        m_busy = false;
        Q_EMIT failed(error);
    };
    download(release.checksums, sums, [=, this](bool ok) {
        if (!ok) {
            fail(I18n::tr("Could not download the update."));
            return;
        }
        download(release.package, file, [=, this](bool ok) {
            QFile s(sums);
            if (!ok || !s.open(QIODevice::ReadOnly)) {
                fail(I18n::tr("Could not download the update."));
                return;
            }
            if (!Update::verifySha256(file, s.readAll(), release.packageName)) {
                QFile::remove(file);
                fail(I18n::tr("The downloaded update is damaged (checksum mismatch). Nothing was installed."));
                return;
            }
            runInstaller(release, file);
        });
    });
}

void Updater::runInstaller(const ReleaseInfo &release, const QString &file)
{
    Q_UNUSED(release)
#ifdef Q_OS_WIN
    // The installer stops this program, replaces it and starts the new version; settings stay.
    const QString lang = currentLanguage() == Language::Ukrainian ? QStringLiteral("uk") : QStringLiteral("en");
    if (!QProcess::startDetached(file, {QStringLiteral("/SILENT"), QStringLiteral("/SUPPRESSMSGBOXES"), QStringLiteral("/NORESTART"),
                                        QStringLiteral("/LANG=") + lang})) {
        m_busy = false;
        Q_EMIT failed(I18n::tr("Could not start the installer."));
        return;
    }
    m_busy = false;
    Q_EMIT installStarted();
#else
    // One password prompt from the system; apt keeps the settings (they live in the home folder).
    auto *apt = new QProcess(this);
    connect(apt, &QProcess::finished, this, [this, apt](int code, QProcess::ExitStatus status) {
        apt->deleteLater();
        m_busy = false;
        if (status != QProcess::NormalExit || code != 0) {
            Q_EMIT failed(code == 126 || code == 127 ? I18n::tr("The update was cancelled.")
                                                     : I18n::tr("The package could not be installed (apt exit code %1).").arg(code));
            return;
        }
        Q_EMIT installed();
    });
    Q_EMIT installStarted();
    apt->start(QStringLiteral("pkexec"), {QStringLiteral("apt-get"), QStringLiteral("install"), QStringLiteral("-y"), file});
#endif
}

} // namespace Snowfall
