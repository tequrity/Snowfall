// Updates from the public GitHub releases: find out whether a newer version exists, and install it where the
// program can do that safely (Windows installer, Linux packages, AppImage), otherwise open the download page.
// A package is installed only when the release's SHA256SUMS carries a valid signature by a built-in key
// (releasesignature.h) and the package matches its line in SHA256SUMS. Design notes: docs/dev/updates.md.
#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>
#include <memory>
#include <optional>

class QNetworkAccessManager;

namespace Snowfall
{

struct Settings;

/// How this copy was installed: decides what "Update" does.
enum class InstallKind {
    WindowsInstaller, // %LOCALAPPDATA%\Programs\Snowfall: download the new setup.exe and run it
    WindowsPortable,  // zip: open the download page (a running exe cannot replace its own folder)
    LinuxDeb,         // /usr/bin/snowfall owned by dpkg: pkexec apt-get install, restart the effect
    LinuxRpmDnf,      // owned by rpm on Fedora: pkexec dnf install
    LinuxRpmZypper,   // owned by rpm on openSUSE: pkexec zypper install
    LinuxPacman,      // owned by pacman (Arch and alike): pkexec pacman -U
    LinuxAppImage,    // $APPIMAGE: replace the file in place (no password)
    Other,            // a development build: open the download page
};

/// The fields of /etc/os-release that pick the package.
struct OsRelease {
    QString id;         // "debian", "ubuntu", "fedora", "opensuse-tumbleweed", "arch"…
    QStringList idLike; // ID_LIKE, split on spaces
    QString versionId;  // "13", "24.04", "42"; empty on rolling releases
    bool isLike(const QString &name) const
    {
        return id == name || idLike.contains(name);
    }
};

/// Which package database owns the running program.
enum class PackageDb {
    None,
    Dpkg,
    Rpm,
    Pacman,
};

/// What the updater updates: the install kind plus what decides the exact file.
struct UpdateTarget {
    InstallKind kind = InstallKind::Other;
    OsRelease os;
    QString appImage; // LinuxAppImage: the running .AppImage file
};

struct ReleaseInfo {
    QString version;   // "1.4.1"
    QUrl page;         // the release page on GitHub
    QUrl package;      // the file this install kind updates from (empty: only the page)
    QString packageName;
    QUrl checksums;    // SHA256SUMS of the release
    QUrl signature;    // SHA256SUMS.sig
    QString pageOnlyReason; // when `package` is empty: why (shown next to the "Download" button); may be empty
};

enum class InstallMode {
    Interactive, // the person clicked "Update to …"
    Automatic,   // AutoInstallUpdates after a background check: no windows of the installer
};

/// Runs helper programs (pkexec, the new AppImage, the Windows installer). Replaced in tests.
class ProcessRunner
{
public:
    virtual ~ProcessRunner() = default;
    /// Run and call `done` with the exit code (-1: could not start or crashed). `env` changes the environment of
    /// the child: a key with an empty value is removed.
    virtual void run(const QString &program, const QStringList &args, const QMap<QString, QString> &env, std::function<void(int)> done) = 0;
    /// Start without waiting (the Windows installer outlives this program).
    virtual bool startDetached(const QString &program, const QStringList &args) = 0;
};
std::shared_ptr<ProcessRunner> systemProcessRunner();

namespace Update
{
/// The latest-release API endpoint (SNOWFALL_UPDATE_URL overrides it, for tests).
QUrl latestReleaseUrl();
/// Compare dotted versions ("1.10.0" > "1.9.3"; a leading "v" is ignored). <0, 0, >0.
int compareVersions(const QString &a, const QString &b);

/// Parse os-release text (KEY=value lines, optional quotes, # comments).
OsRelease parseOsRelease(const QByteArray &text);
/// This system's os-release: $SNOWFALL_OS_RELEASE (tests), /etc/os-release, /usr/lib/os-release.
OsRelease readOsRelease();
/// Ask dpkg-query / rpm / pacman (those that exist) which one owns `file`.
PackageDb packageOwner(const QString &file);
/// The install kind of a Linux program at `program` (pure: the facts are passed in).
InstallKind linuxInstallKind(const QString &program, bool fromAppImage, PackageDb owner, const OsRelease &os);
/// The install kind of this program (detected once).
InstallKind installKind();
/// Everything needed to pick the update file for this program.
UpdateTarget thisTarget();

/// Name of the release file for an install kind on this system, or empty when it updates through the page.
QString packageName(InstallKind kind, const QString &version, const OsRelease &os);
/// Whether the AppImage file and its folder can be written (so it can be replaced in place).
bool appImageReplaceable(const QString &appImage);
/// The command (program first) that installs a downloaded package with one password prompt; empty for kinds
/// that do not install through the system package manager.
QStringList installCommand(InstallKind kind, const QString &file);
/// Installs without asking for a password (per-user Windows installer, AppImage).
bool installsWithoutPassword(InstallKind kind);
/// AutoInstallUpdates policy: install `release` right after a background check?
bool shouldInstallAutomatically(const Settings &settings, InstallKind kind, const ReleaseInfo &release);

/// Parse GitHub's "latest release" JSON. Empty on malformed data, drafts or pre-releases. The package is only set
/// when the release has it together with SHA256SUMS and SHA256SUMS.sig (the signature itself is checked later).
std::optional<ReleaseInfo> parseLatest(const QByteArray &json, const UpdateTarget &target);
/// Same for `kind` on this system (os-release, $APPIMAGE).
std::optional<ReleaseInfo> parseLatest(const QByteArray &json, InstallKind kind);
/// Whether `file` has the SHA-256 listed for `name` in a SHA256SUMS text ("<hex>  <name>" lines).
bool verifySha256(const QString &file, const QByteArray &sums, const QString &name);
/// True at most once a day (remembers the time of the last automatic check in the settings file).
bool dueForDailyCheck();
} // namespace Update

class Updater : public QObject
{
    Q_OBJECT
public:
    /// What the updater works with. forThisProgram() is the only source in the program; tests build their own
    /// (a throwaway signing key, a fake AppImage, a recording process runner).
    struct Options {
        UpdateTarget target;
        QList<QByteArray> trustedKeys; // base64 Ed25519 public keys
        QString currentVersion;
        std::function<bool()> userInstalled; // AppImage: `install-user` was done (re-run it from the new file)
        std::shared_ptr<ProcessRunner> runner;
        static Options forThisProgram();
    };

    explicit Updater(QObject *parent = nullptr);
    explicit Updater(Options options, QObject *parent = nullptr);

    /// Ask GitHub for the latest release; emits available(), upToDate() or failed(). For an installable release
    /// the signature of SHA256SUMS is checked first; without a valid one only the page is offered, with the reason.
    void check();
    /// Download, verify and start installing `release` (or open its page). Emits progress() and failed();
    /// installStarted() when the installer runs (on Windows the program is closed by it).
    void install(const ReleaseInfo &release, InstallMode mode = InstallMode::Interactive);
    bool isBusy() const
    {
        return m_busy;
    }
    InstallKind installKind() const
    {
        return m_opt.target.kind;
    }

Q_SIGNALS:
    void available(const Snowfall::ReleaseInfo &release);
    void upToDate();
    void failed(const QString &error);
    void progress(int percent);
    void installStarted();
    /// Linux packages and the AppImage: the new version is in place; the caller restarts the effect.
    void installed();

private:
    void fetch(const QUrl &url, const std::function<void(bool, const QByteArray &)> &done);
    void download(const QUrl &url, const QString &path, const std::function<void(bool)> &done);
    void verifyRelease(ReleaseInfo release);
    void runInstaller(const ReleaseInfo &release, const QString &file, InstallMode mode);
    void replaceAppImage(const ReleaseInfo &release, const QString &part);
    void fail(const QString &error);

    Options m_opt;
    QNetworkAccessManager *m_net;
    bool m_busy = false;
};

} // namespace Snowfall
