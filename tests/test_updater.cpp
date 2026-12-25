// Updates: version comparison, GitHub's release JSON, checksum verification and the network path against a
// local HTTP server (never the real GitHub).
#include "updater.h"
#include "settingsfile.h"
#include "settingsstore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

#include <map>

using namespace Snowfall;

namespace
{
QByteArray releaseJson(const QString &tag, const QString &base, bool prerelease = false, bool withSums = true)
{
    const QString v = tag.mid(1);
    QString assets = QStringLiteral("{\"name\":\"snowfall_%1_amd64.deb\",\"browser_download_url\":\"%2/deb\"},"
                                    "{\"name\":\"Snowfall-%1-windows-setup.exe\",\"browser_download_url\":\"%2/exe\"}")
                         .arg(v, base);
    if (withSums) {
        assets += QStringLiteral(",{\"name\":\"SHA256SUMS\",\"browser_download_url\":\"%1/sums\"}").arg(base);
    }
    return QStringLiteral("{\"tag_name\":\"%1\",\"html_url\":\"https://example.invalid/release\",\"draft\":false,"
                          "\"prerelease\":%2,\"assets\":[%3]}")
        .arg(tag, prerelease ? QStringLiteral("true") : QStringLiteral("false"), assets)
        .toUtf8();
}

// Minimal HTTP server: path -> (status, body).
class FakeServer : public QTcpServer
{
public:
    std::map<QByteArray, std::pair<int, QByteArray>> routes;
    FakeServer()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, s, [this, s] {
                    const QByteArray path = s->readLine().split(' ').value(1);
                    const auto it = routes.find(path);
                    const int status = it == routes.end() ? 404 : it->second.first;
                    const QByteArray body = it == routes.end() ? QByteArray() : it->second.second;
                    s->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Length: " + QByteArray::number(body.size())
                             + "\r\nConnection: close\r\n\r\n" + body);
                    s->disconnectFromHost();
                });
            }
        });
    }
    QString base() const
    {
        return QStringLiteral("http://127.0.0.1:%1").arg(serverPort());
    }
};
} // namespace

class TestUpdater : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void versionsCompareNumerically()
    {
        QVERIFY(Update::compareVersions(QStringLiteral("1.10.0"), QStringLiteral("1.9.3")) > 0);
        QVERIFY(Update::compareVersions(QStringLiteral("v1.4.0"), QStringLiteral("1.4.0")) == 0);
        QVERIFY(Update::compareVersions(QStringLiteral("1.4.0"), QStringLiteral("1.4.1")) < 0);
        QVERIFY(Update::compareVersions(QStringLiteral("2.0"), QStringLiteral("1.99.99")) > 0);
    }
    void releaseOffersThePackageOfThisInstallKindWithItsChecksums()
    {
        const auto deb = Update::parseLatest(releaseJson(QStringLiteral("v1.5.0"), QStringLiteral("https://x")), InstallKind::LinuxDeb);
        QVERIFY(deb);
        QCOMPARE(deb->version, QStringLiteral("1.5.0"));
        QCOMPARE(deb->packageName, QStringLiteral("snowfall_1.5.0_amd64.deb"));
        QCOMPARE(deb->package, QUrl(QStringLiteral("https://x/deb")));
        QCOMPARE(deb->checksums, QUrl(QStringLiteral("https://x/sums")));
        const auto exe = Update::parseLatest(releaseJson(QStringLiteral("v1.5.0"), QStringLiteral("https://x")), InstallKind::WindowsInstaller);
        QCOMPARE(exe->package, QUrl(QStringLiteral("https://x/exe")));
    }
    void portableAndAppImageOnlyGetTheDownloadPage()
    {
        for (InstallKind k : {InstallKind::WindowsPortable, InstallKind::LinuxAppImage, InstallKind::Other}) {
            const auto r = Update::parseLatest(releaseJson(QStringLiteral("v1.5.0"), QStringLiteral("https://x")), k);
            QVERIFY(r);
            QVERIFY(!r->package.isValid());
            QCOMPARE(r->page, QUrl(QStringLiteral("https://example.invalid/release")));
        }
    }
    void noChecksumsMeansNoAutomaticInstall()
    {
        const auto r = Update::parseLatest(releaseJson(QStringLiteral("v1.5.0"), QStringLiteral("https://x"), false, false), InstallKind::LinuxDeb);
        QVERIFY(r);
        QVERIFY(!r->package.isValid());
    }
    void preReleasesAndGarbageAreIgnored()
    {
        QVERIFY(!Update::parseLatest(releaseJson(QStringLiteral("v1.5.0"), QStringLiteral("https://x"), true), InstallKind::LinuxDeb));
        QVERIFY(!Update::parseLatest(releaseJson(QStringLiteral("latest"), QStringLiteral("https://x")), InstallKind::LinuxDeb));
        QVERIFY(!Update::parseLatest("not json", InstallKind::LinuxDeb));
    }
    void checksumMustMatchTheNamedFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("pkg.deb"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("package bytes");
        f.close();
        const QByteArray hash = QCryptographicHash::hash("package bytes", QCryptographicHash::Sha256).toHex();
        QVERIFY(Update::verifySha256(path, "0000  other.exe\n" + hash + "  pkg.deb\n", QStringLiteral("pkg.deb")));
        QVERIFY(!Update::verifySha256(path, QByteArray(64, 'a') + "  pkg.deb\n", QStringLiteral("pkg.deb")));
        QVERIFY(!Update::verifySha256(path, hash + "  other.deb\n", QStringLiteral("pkg.deb")));
    }
    void checkReportsANewerRelease()
    {
        FakeServer server;
        server.routes["/latest"] = {200, releaseJson(QStringLiteral("v99.0.0"), server.base())};
        qputenv("SNOWFALL_UPDATE_URL", (server.base() + QStringLiteral("/latest")).toUtf8());
        Updater u;
        QSignalSpy available(&u, &Updater::available);
        u.check();
        QVERIFY(available.wait(5000));
        QCOMPARE(available.first().first().value<ReleaseInfo>().version, QStringLiteral("99.0.0"));
    }
    void checkReportsUpToDate()
    {
        FakeServer server;
        server.routes["/latest"] = {200, releaseJson(QStringLiteral("v") + QStringLiteral(SNOWFALL_VERSION), server.base())};
        qputenv("SNOWFALL_UPDATE_URL", (server.base() + QStringLiteral("/latest")).toUtf8());
        Updater u;
        QSignalSpy upToDate(&u, &Updater::upToDate);
        u.check();
        QVERIFY(upToDate.wait(5000));
    }
    void checkFailsOnAServerError()
    {
        FakeServer server;
        server.routes["/latest"] = {500, "oops"};
        qputenv("SNOWFALL_UPDATE_URL", (server.base() + QStringLiteral("/latest")).toUtf8());
        Updater u;
        QSignalSpy failed(&u, &Updater::failed);
        u.check();
        QVERIFY(failed.wait(5000));
    }
    void aDamagedDownloadIsNeverInstalled()
    {
        FakeServer server;
        server.routes["/sums"] = {200, QByteArray(64, 'b') + "  snowfall_99.0.0_amd64.deb\n"};
        server.routes["/deb"] = {200, "tampered"};
        ReleaseInfo r;
        r.version = QStringLiteral("99.0.0");
        r.packageName = QStringLiteral("snowfall_99.0.0_amd64.deb");
        r.package = QUrl(server.base() + QStringLiteral("/deb"));
        r.checksums = QUrl(server.base() + QStringLiteral("/sums"));
        Updater u;
        QSignalSpy failed(&u, &Updater::failed);
        QSignalSpy started(&u, &Updater::installStarted);
        u.install(r);
        QVERIFY(failed.wait(5000));
        QVERIFY(failed.first().first().toString().contains(QStringLiteral("checksum")));
        QCOMPARE(started.count(), 0);
        QVERIFY(!u.isBusy());
    }
    void automaticCheckHappensAtMostOnceADay()
    {
        {
            auto store = openSettingsStore();
            store->setValue(QStringLiteral("LastUpdateCheck"), QString());
            store->sync();
        }
        QVERIFY(Update::dueForDailyCheck());
        QVERIFY(!Update::dueForDailyCheck());
    }
};

QTEST_GUILESS_MAIN(TestUpdater)
#include "test_updater.moc"
