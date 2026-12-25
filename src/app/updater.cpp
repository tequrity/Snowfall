#include "updater.h"

#include "i18n.h"
#include "language.h"
#include "releasesignature.h"
#include "settings.h"
#include "settingsfile.h"
#include "settingsstore.h"
#ifndef Q_OS_WIN
#include "userinstall.h"
#endif

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>

#include <filesystem>

namespace Snowfall
{

namespace
{
class SystemProcessRunner : public ProcessRunner
{
public:
    void run(const QString &program, const QStringList &args, const QMap<QString, QString> &env, std::function<void(int)> done) override
    {
        auto *p = new QProcess;
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        for (auto it = env.begin(); it != env.end(); ++it) {
            if (it.value().isEmpty()) {
                e.remove(it.key());
            } else {
                e.insert(it.key(), it.value());
            }
        }
        p->setProcessEnvironment(e);
        p->setProcessChannelMode(QProcess::ForwardedChannels);
        auto finish = std::make_shared<std::function<void(int)>>(std::move(done));
        QObject::connect(p, &QProcess::finished, p, [p, finish](int code, QProcess::ExitStatus status) {
            p->deleteLater();
            if (*finish) {
                (*finish)(status == QProcess::NormalExit ? code : -1);
                *finish = nullptr;
            }
        });
        QObject::connect(p, &QProcess::errorOccurred, p, [p, finish](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart && *finish) {
                p->deleteLater();
                (*finish)(-1);
                *finish = nullptr;
            }
        });
        p->start(program, args);
    }
    bool startDetached(const QString &program, const QStringList &args) override
    {
        return QProcess::startDetached(program, args);
    }
};
} // namespace

std::shared_ptr<ProcessRunner> systemProcessRunner()
{
    return std::make_shared<SystemProcessRunner>();
}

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

OsRelease parseOsRelease(const QByteArray &text)
{
    OsRelease os;
    for (const QByteArray &raw : text.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        const qsizetype eq = line.indexOf(QLatin1Char('='));
        if (line.startsWith(QLatin1Char('#')) || eq <= 0) {
            continue;
        }
        const QString key = line.left(eq);
        QString value = line.mid(eq + 1).trimmed();
        if (value.size() >= 2 && (value.front() == QLatin1Char('"') || value.front() == QLatin1Char('\'')) && value.back() == value.front()) {
            value = value.mid(1, value.size() - 2);
        }
        if (key == QLatin1String("ID")) {
            os.id = value.toLower();
        } else if (key == QLatin1String("ID_LIKE")) {
            os.idLike = value.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        } else if (key == QLatin1String("VERSION_ID")) {
            os.versionId = value;
        }
    }
    return os;
}

OsRelease readOsRelease()
{
    const QString custom = qEnvironmentVariable("SNOWFALL_OS_RELEASE");
    const QStringList paths = custom.isEmpty() ? QStringList{QStringLiteral("/etc/os-release"), QStringLiteral("/usr/lib/os-release")} : QStringList{custom};
    for (const QString &path : paths) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            return parseOsRelease(f.readAll());
        }
    }
    return {};
}

PackageDb packageOwner(const QString &file)
{
#ifdef Q_OS_WIN
    Q_UNUSED(file)
    return PackageDb::None;
#else
    const struct {
        const char *tool;
        QStringList args;
        PackageDb db;
    } probes[] = {
        {"dpkg-query", {QStringLiteral("-S"), file}, PackageDb::Dpkg},
        {"rpm", {QStringLiteral("-qf"), file}, PackageDb::Rpm},
        {"pacman", {QStringLiteral("-Qo"), file}, PackageDb::Pacman},
    };
    for (const auto &probe : probes) {
        const QString tool = QStandardPaths::findExecutable(QString::fromLatin1(probe.tool));
        if (tool.isEmpty()) {
            continue;
        }
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(tool, probe.args);
        if (p.waitForFinished(5000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) {
            return probe.db;
        }
    }
    return PackageDb::None;
#endif
}

InstallKind linuxInstallKind(const QString &program, bool fromAppImage, PackageDb owner, const OsRelease &os)
{
    if (fromAppImage) {
        return InstallKind::LinuxAppImage;
    }
    if (!program.startsWith(QLatin1String("/usr/"))) {
        return InstallKind::Other;
    }
    switch (owner) {
    case PackageDb::Dpkg:
        return InstallKind::LinuxDeb;
    case PackageDb::Pacman:
        return InstallKind::LinuxPacman;
    case PackageDb::Rpm:
        return os.isLike(QStringLiteral("suse")) || os.id.startsWith(QLatin1String("opensuse")) ? InstallKind::LinuxRpmZypper : InstallKind::LinuxRpmDnf;
    case PackageDb::None:
        break;
    }
    return InstallKind::Other; // copied to /usr by hand or by `cmake --install`: no package manager to update it
}

InstallKind installKind()
{
#ifdef Q_OS_WIN
    return isPortableInstall() ? InstallKind::WindowsPortable : InstallKind::WindowsInstaller;
#else
    static const InstallKind kind = [] {
        const bool appImage = !qEnvironmentVariable("APPIMAGE").isEmpty();
        const QString program = QCoreApplication::applicationFilePath();
        const PackageDb owner = appImage || !program.startsWith(QLatin1String("/usr/")) ? PackageDb::None : packageOwner(program);
        return linuxInstallKind(program, appImage, owner, readOsRelease());
    }();
    return kind;
#endif
}

UpdateTarget thisTarget()
{
    UpdateTarget t;
    t.kind = installKind();
    t.os = readOsRelease(); // none on Windows (unless SNOWFALL_OS_RELEASE, in tests)
#ifndef Q_OS_WIN
    t.appImage = qEnvironmentVariable("APPIMAGE");
#endif
    return t;
}

QString packageName(InstallKind kind, const QString &version, const OsRelease &os)
{
    static const QRegularExpression ubuntuVersion(QStringLiteral("^\\d+\\.\\d+$"));
    static const QRegularExpression fedoraVersion(QStringLiteral("^\\d+$"));
    switch (kind) {
    case InstallKind::WindowsInstaller:
        return QStringLiteral("Snowfall-%1-windows-setup.exe").arg(version);
    case InstallKind::LinuxDeb:
        // The effect is bound to the exact KWin of the distribution: only exact matches, no guessing for derivatives.
        if (os.id == QLatin1String("debian") && os.versionId == QLatin1String("13")) {
            return QStringLiteral("snowfall_%1_amd64.deb").arg(version);
        }
        if (os.id == QLatin1String("ubuntu") && ubuntuVersion.match(os.versionId).hasMatch()) {
            return QStringLiteral("snowfall_%1_ubuntu%2_amd64.deb").arg(version, os.versionId);
        }
        return QString();
    case InstallKind::LinuxRpmDnf:
        if (os.id == QLatin1String("fedora") && fedoraVersion.match(os.versionId).hasMatch()) {
            return QStringLiteral("snowfall-%1-1.fc%2.x86_64.rpm").arg(version, os.versionId);
        }
        return QString();
    case InstallKind::LinuxRpmZypper:
        if (os.id == QLatin1String("opensuse-tumbleweed")) {
            return QStringLiteral("snowfall-%1-1.tw.x86_64.rpm").arg(version);
        }
        return QString();
    case InstallKind::LinuxPacman:
        // Arch and the distributions that use its repositories directly; Manjaro holds packages back for weeks.
        if (os.isLike(QStringLiteral("arch")) && os.id != QLatin1String("manjaro")) {
            return QStringLiteral("snowfall-%1-1-x86_64.pkg.tar.zst").arg(version);
        }
        return QString();
    case InstallKind::LinuxAppImage:
        return QStringLiteral("Snowfall-%1-x86_64.AppImage").arg(version);
    case InstallKind::WindowsPortable:
    case InstallKind::Other:
        break;
    }
    return QString();
}

bool appImageReplaceable(const QString &appImage)
{
    if (appImage.isEmpty()) {
        return false;
    }
    const QFileInfo fi(appImage);
    return fi.isFile() && fi.isWritable() && QFileInfo(fi.absolutePath()).isWritable();
}

QStringList installCommand(InstallKind kind, const QString &file)
{
    const QString pkexec = QStringLiteral("pkexec");
    switch (kind) {
    case InstallKind::LinuxDeb:
        return {pkexec, QStringLiteral("apt-get"), QStringLiteral("install"), QStringLiteral("-y"), file};
    case InstallKind::LinuxRpmDnf:
        return {pkexec, QStringLiteral("dnf"), QStringLiteral("install"), QStringLiteral("-y"), file};
    case InstallKind::LinuxRpmZypper:
        // The rpm itself is not GPG-signed: its integrity comes from the signed SHA256SUMS checked before this.
        return {pkexec, QStringLiteral("zypper"), QStringLiteral("--non-interactive"), QStringLiteral("install"), QStringLiteral("--allow-unsigned-rpm"), file};
    case InstallKind::LinuxPacman:
        return {pkexec, QStringLiteral("pacman"), QStringLiteral("-U"), QStringLiteral("--noconfirm"), file};
    default:
        return {};
    }
}

bool installsWithoutPassword(InstallKind kind)
{
    return kind == InstallKind::WindowsInstaller || kind == InstallKind::LinuxAppImage;
}

bool shouldInstallAutomatically(const Settings &settings, InstallKind kind, const ReleaseInfo &release)
{
    return settings.checkUpdates && settings.autoInstallUpdates && installsWithoutPassword(kind) && release.package.isValid();
}

namespace
{
QString pageReason(const UpdateTarget &target)
{
    switch (target.kind) {
    case InstallKind::WindowsPortable:
        return I18n::tr("The portable version cannot replace its own folder while it runs, so the download page opens instead.");
    case InstallKind::LinuxAppImage:
        return I18n::tr("The AppImage file or its folder is not writable, so the download page opens instead.");
    case InstallKind::Other:
        return QString(); // a development build
    default:
        return I18n::tr("The release has no package for this system, so the download page opens instead.");
    }
}

QString unsignedReason()
{
    return I18n::tr("This release is not signed, so it cannot be installed from here: the download page opens instead.");
}
} // namespace

std::optional<ReleaseInfo> parseLatest(const QByteArray &json, const UpdateTarget &target)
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
    QString wanted = packageName(target.kind, r.version, target.os);
    if (target.kind == InstallKind::LinuxAppImage && !appImageReplaceable(target.appImage)) {
        wanted.clear();
    }
    QUrl package, sums, sig;
    for (const QJsonValue &v : o.value(QStringLiteral("assets")).toArray()) {
        const QJsonObject a = v.toObject();
        const QString name = a.value(QStringLiteral("name")).toString();
        const QUrl url(a.value(QStringLiteral("browser_download_url")).toString());
        if (name == QLatin1String("SHA256SUMS")) {
            sums = url;
        } else if (name == QLatin1String("SHA256SUMS.sig")) {
            sig = url;
        } else if (!wanted.isEmpty() && name == wanted) {
            package = url;
        }
    }
    if (!package.isValid()) {
        r.pageOnlyReason = pageReason(target);
    } else if (!sums.isValid() || !sig.isValid()) {
        r.pageOnlyReason = unsignedReason(); // releases before 1.5.0, or a broken upload
    } else {
        r.package = package;
        r.packageName = wanted;
        r.checksums = sums;
        r.signature = sig;
    }
    return r;
}

std::optional<ReleaseInfo> parseLatest(const QByteArray &json, InstallKind kind)
{
    UpdateTarget t = thisTarget();
    t.kind = kind;
    return parseLatest(json, t);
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
int transferTimeoutMs()
{
#ifdef SNOWFALL_UPDATE_E2E
    // End-to-end test builds only: the "server never answers" case should not wait a minute.
    if (const int ms = qEnvironmentVariableIntValue("SNOWFALL_TEST_UPDATE_TIMEOUT_MS"); ms > 0) {
        return ms;
    }
#endif
    return 60000;
}

QNetworkRequest request(const QUrl &url)
{
    QNetworkRequest r(url);
    r.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Snowfall/%1").arg(QStringLiteral(SNOWFALL_VERSION)));
    r.setRawHeader("Accept", "application/vnd.github+json");
    r.setTransferTimeout(transferTimeoutMs());
    return r;
}

std::filesystem::path fsPath(const QString &path)
{
#ifdef Q_OS_WIN
    return std::filesystem::path(path.toStdWString());
#else
    return std::filesystem::path(QFile::encodeName(path).toStdString());
#endif
}

// Why the release check failed, in words for people: GitHub's rate limit (60 unauthenticated API requests an hour
// per address, answered with 403 and X-RateLimit-Remaining: 0, or 429), another HTTP error, no answer in time.
// Network-level errors ("Connection refused", "Host … not found") keep Qt's text.
QString checkFailure(QNetworkReply *reply)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 429 || (status == 403 && reply->rawHeader("X-RateLimit-Remaining").trimmed() == "0")) {
        const QDateTime now = QDateTime::currentDateTime();
        QDateTime until;
        bool ok = false;
        if (const qint64 reset = reply->rawHeader("X-RateLimit-Reset").trimmed().toLongLong(&ok); ok && reset > 0) {
            until = QDateTime::fromSecsSinceEpoch(reset).toLocalTime();
        } else if (const int after = reply->rawHeader("Retry-After").trimmed().toInt(&ok); ok && after > 0) {
            until = now.addSecs(after);
        }
        if (until.isValid() && until > now && until < now.addDays(1)) {
            return I18n::tr("GitHub limits how often it can be asked from one network. Try again later (after %1).")
                .arg(QLocale().toString(until.time(), QLocale::ShortFormat));
        }
        return I18n::tr("GitHub limits how often it can be asked from one network. Try again later.");
    }
    if (status >= 400) {
        return I18n::tr("GitHub answered with error %1. Try again later.").arg(status);
    }
    switch (reply->error()) {
    case QNetworkReply::OperationCanceledError: // the transfer timeout (the updater never aborts a check itself)
    case QNetworkReply::TimeoutError:
        return I18n::tr("GitHub did not answer in time. Check the internet connection and try again later.");
    default:
        return reply->errorString();
    }
}

QString badSignatureReason()
{
    return I18n::tr("The release signature is not valid, so it cannot be installed from here: the download page opens instead.");
}
} // namespace

Updater::Options Updater::Options::forThisProgram()
{
    Options o;
    o.target = Update::thisTarget();
    o.trustedKeys = Update::trustedReleaseKeys();
    o.currentVersion = QStringLiteral(SNOWFALL_VERSION);
#ifndef Q_OS_WIN
    o.userInstalled = [] {
        return UserInstall().isInstalled();
    };
#else
    o.userInstalled = [] {
        return false;
    };
#endif
    o.runner = systemProcessRunner();
    return o;
}

Updater::Updater(QObject *parent)
    : Updater(Options::forThisProgram(), parent)
{
}

Updater::Updater(Options options, QObject *parent)
    : QObject(parent)
    , m_opt(std::move(options))
    , m_net(new QNetworkAccessManager(this))
{
    if (!m_opt.runner) {
        m_opt.runner = systemProcessRunner();
    }
}

void Updater::fail(const QString &error)
{
    m_busy = false;
    Q_EMIT failed(error);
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
        if (reply->error() != QNetworkReply::NoError) {
            fail(I18n::tr("Could not check for updates: %1").arg(checkFailure(reply)));
            return;
        }
        const auto release = Update::parseLatest(reply->readAll(), m_opt.target);
        if (!release) {
            fail(I18n::tr("Could not check for updates: unexpected answer from GitHub."));
        } else if (Update::compareVersions(release->version, m_opt.currentVersion) <= 0) {
            m_busy = false;
            Q_EMIT upToDate();
        } else if (!release->package.isValid()) {
            m_busy = false;
            Q_EMIT available(*release);
        } else {
            verifyRelease(*release);
        }
    });
}

// Before "Update to …" is offered: SHA256SUMS must be signed by a trusted key. Otherwise only the page.
void Updater::verifyRelease(ReleaseInfo release)
{
    QPointer<Updater> self(this);
    fetch(release.checksums, [this, self, release](bool ok, const QByteArray &sums) mutable {
        if (!self) {
            return;
        }
        fetch(release.signature, [this, self, release, ok, sums](bool sigOk, const QByteArray &sig) mutable {
            if (!self) {
                return;
            }
            if (!ok || !sigOk || !Update::verifyReleaseSignature(sums, sig, m_opt.trustedKeys)) {
                release.package.clear();
                release.packageName.clear();
                release.pageOnlyReason = ok && sigOk ? badSignatureReason() : I18n::tr("Could not download the release signature, so the download page opens instead.");
            }
            m_busy = false;
            Q_EMIT available(release);
        });
    });
}

void Updater::fetch(const QUrl &url, const std::function<void(bool, const QByteArray &)> &done)
{
    if (!url.isValid()) {
        done(false, QByteArray());
        return;
    }
    QNetworkReply *reply = m_net->get(request(url));
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        const bool ok = reply->error() == QNetworkReply::NoError;
        done(ok, ok ? reply->readAll() : QByteArray());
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

void Updater::install(const ReleaseInfo &release, InstallMode mode)
{
    if (m_busy) {
        return;
    }
    if (!release.package.isValid()) {
        QDesktopServices::openUrl(release.page.isValid() ? release.page : QUrl(QStringLiteral("https://github.com/tequrity/Snowfall/releases/latest")));
        return;
    }
    m_busy = true;
    QString file;
    if (m_opt.target.kind == InstallKind::LinuxAppImage) {
        // Next to the running file: the final rename stays on one file system, so it is atomic.
        file = QFileInfo(m_opt.target.appImage).absolutePath() + QStringLiteral("/.") + release.packageName + QStringLiteral(".part");
    } else {
        const QString dir = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QStringLiteral("snowfall-update"));
        QDir(dir).removeRecursively();
        QDir().mkpath(dir);
        file = dir + QLatin1Char('/') + release.packageName;
    }
    QPointer<Updater> self(this);
    fetch(release.checksums, [=, this](bool ok, const QByteArray &sums) {
        if (!self) {
            return;
        }
        if (!ok) {
            fail(I18n::tr("Could not download the update."));
            return;
        }
        fetch(release.signature, [=, this](bool, const QByteArray &sig) {
            if (!self) {
                return;
            }
            download(release.package, file, [=, this](bool ok) {
                if (!self) {
                    return;
                }
                if (!ok) {
                    QFile::remove(file);
                    fail(I18n::tr("Could not download the update."));
                    return;
                }
                if (!Update::verifySha256(file, sums, release.packageName)) {
                    QFile::remove(file);
                    fail(I18n::tr("The downloaded update is damaged (checksum mismatch). Nothing was installed."));
                    return;
                }
                if (!Update::verifyReleaseSignature(sums, sig, m_opt.trustedKeys)) {
                    QFile::remove(file);
                    fail(I18n::tr("The update is not signed by Snowfall (signature check failed). Nothing was installed."));
                    return;
                }
                runInstaller(release, file, mode);
            });
        });
    });
}

void Updater::runInstaller(const ReleaseInfo &release, const QString &file, InstallMode mode)
{
    const InstallKind kind = m_opt.target.kind;
    if (kind == InstallKind::WindowsInstaller) {
        // The installer stops this program, replaces it and starts the new version; settings stay.
        const QString lang = currentLanguage() == Language::Ukrainian ? QStringLiteral("uk") : QStringLiteral("en");
        const QString quiet = mode == InstallMode::Automatic ? QStringLiteral("/VERYSILENT") : QStringLiteral("/SILENT");
        if (mode == InstallMode::Automatic) {
            // The new version, started by the installer, says "Snowfall updated to …" once (trayapp.cpp).
            auto store = openSettingsStore();
            store->setValue(QStringLiteral("UpdatedNotice"), release.version);
            store->sync();
        }
        if (!m_opt.runner->startDetached(file, {quiet, QStringLiteral("/SUPPRESSMSGBOXES"), QStringLiteral("/NORESTART"), QStringLiteral("/LANG=") + lang})) {
            fail(I18n::tr("Could not start the installer."));
            return;
        }
        m_busy = false;
        Q_EMIT installStarted();
        return;
    }
    if (kind == InstallKind::LinuxAppImage) {
        replaceAppImage(release, file);
        return;
    }
    const QStringList command = Update::installCommand(kind, file);
    if (command.isEmpty()) {
        fail(I18n::tr("This copy of Snowfall cannot install updates by itself."));
        return;
    }
    // One password prompt from the system; the package manager keeps the settings (they live in the home folder).
    const QString tool = command.value(1);
    QPointer<Updater> self(this);
    Q_EMIT installStarted();
    m_opt.runner->run(command.first(), command.mid(1), {}, [this, self, tool](int code) {
        if (!self) {
            return;
        }
        if (code != 0) {
            fail(code == 126 || code == 127 ? I18n::tr("The update was cancelled.")
                                            : I18n::tr("The package could not be installed (%1 exit code %2).").arg(tool).arg(code));
            return;
        }
        m_busy = false;
        Q_EMIT installed();
    });
}

// The verified `part` replaces the running AppImage: under the new version's name when the old name carried the
// old version (the old file goes only once everything worked), otherwise atomically under the same name.
void Updater::replaceAppImage(const ReleaseInfo &release, const QString &part)
{
    const QString old = QFileInfo(m_opt.target.appImage).absoluteFilePath();
    const QFileInfo oldInfo(old);
    const bool versionedName = !m_opt.currentVersion.isEmpty() && oldInfo.fileName().contains(m_opt.currentVersion);
    const QString target = versionedName ? oldInfo.absolutePath() + QLatin1Char('/') + release.packageName : old;
    QFile::setPermissions(part, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                                    | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther);
    std::error_code ec;
    std::filesystem::rename(fsPath(part), fsPath(target), ec); // replaces an existing target atomically
    if (ec) {
        QFile::remove(part);
        fail(I18n::tr("Could not replace the AppImage: %1").arg(QString::fromLocal8Bit(ec.message().c_str())));
        return;
    }
    QPointer<Updater> self(this);
    auto finish = [this, self, old, target] {
        if (!self) {
            return;
        }
        if (target != old) {
            QFile::remove(old);
        }
        m_opt.target.appImage = target;
        m_busy = false;
        Q_EMIT installed();
    };
    if (!m_opt.userInstalled || !m_opt.userInstalled()) {
        finish();
        return;
    }
    // The menu entry, the `snowfall` link and the effect in the home folder must come from the new file. The
    // child gets its own AppImage variables, not those of this (old) mounted image.
    Q_EMIT installStarted();
    m_opt.runner->run(target, {QStringLiteral("install-user"), QStringLiteral("--yes")},
                      {{QStringLiteral("APPIMAGE"), target}, {QStringLiteral("APPDIR"), QString()}, {QStringLiteral("ARGV0"), QString()},
                       {QStringLiteral("OWD"), QString()}},
                      [this, self, finish, target, version = release.version](int code) {
                          if (!self) {
                              return;
                          }
                          if (code != 0) {
                              // The new file is in place; the old one stays so the existing links keep working.
                              fail(I18n::tr("Snowfall %1 is downloaded, but refreshing the installation in the home folder failed. Run: %2 install-user")
                                       .arg(version, target));
                              return;
                          }
                          finish();
                      });
}

} // namespace Snowfall
