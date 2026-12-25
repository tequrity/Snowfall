// Updates from the public GitHub releases: find out whether a newer version exists, and install it where the
// program can do that safely (Windows installer, Linux .deb), otherwise open the download page.
#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>
#include <optional>

class QNetworkAccessManager;
class QNetworkReply;

namespace Snowfall
{

/// How this copy was installed: decides what "Update" does.
enum class InstallKind {
    WindowsInstaller, // %LOCALAPPDATA%\Programs\Snowfall: download the new setup.exe and run it
    WindowsPortable,  // zip: open the download page
    LinuxDeb,         // /usr/bin/snowfall: download the .deb, install with pkexec, restart the effect
    LinuxAppImage,    // open the download page
    Other,            // a development build: open the download page
};

struct ReleaseInfo {
    QString version;   // "1.4.1"
    QUrl page;         // the release page on GitHub
    QUrl package;      // the file this install kind updates from (empty: only the page)
    QString packageName;
    QUrl checksums;    // SHA256SUMS of the release
};

namespace Update
{
/// The latest-release API endpoint (SNOWFALL_UPDATE_URL overrides it, for tests).
QUrl latestReleaseUrl();
/// Compare dotted versions ("1.10.0" > "1.9.3"; a leading "v" is ignored). <0, 0, >0.
int compareVersions(const QString &a, const QString &b);
InstallKind installKind();
/// Name of the release file for an install kind, or empty when it updates through the download page.
QString packageName(InstallKind kind, const QString &version);
/// Parse GitHub's "latest release" JSON. Empty on malformed data, drafts or pre-releases.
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
    explicit Updater(QObject *parent = nullptr);

    /// Ask GitHub for the latest release; emits available(), upToDate() or failed().
    void check();
    /// Download, verify and start installing `release` (or open its page). Emits progress() and failed();
    /// installStarted() when the installer runs (on Windows the program is closed by it).
    void install(const ReleaseInfo &release);
    bool isBusy() const
    {
        return m_busy;
    }

Q_SIGNALS:
    void available(const Snowfall::ReleaseInfo &release);
    void upToDate();
    void failed(const QString &error);
    void progress(int percent);
    void installStarted();
    /// LinuxDeb: the package is installed; the caller restarts the effect.
    void installed();

private:
    void download(const QUrl &url, const QString &path, const std::function<void(bool)> &done);
    void runInstaller(const ReleaseInfo &release, const QString &file);

    QNetworkAccessManager *m_net;
    bool m_busy = false;
};

} // namespace Snowfall
