// Updates: version comparison, GitHub's release JSON, checksum and signature verification, the package choice per
// distribution, the AppImage replacement and the network path against a local HTTP server (never the real GitHub).
// Signing keys are throwaway keys made here; the real release key never takes part.
#include "releasesignature.h"
#include "settings.h"
#include "updater.h"
#include "settingsfile.h"
#include "settingsstore.h"

#include <monocypher-ed25519.h>

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTimer>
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
        assets += QStringLiteral(",{\"name\":\"SHA256SUMS.sig\",\"browser_download_url\":\"%1/sig\"}").arg(base); // since 1.5.0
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

// A throwaway Ed25519 key pair (Monocypher), only for these tests.
struct TestKey {
    QByteArray secret = QByteArray(64, 0);
    QByteArray pub = QByteArray(32, 0);
    TestKey()
    {
        QByteArray seed(32, 0);
        QRandomGenerator::global()->fillRange(reinterpret_cast<quint32 *>(seed.data()), 8);
        crypto_ed25519_key_pair(reinterpret_cast<uint8_t *>(secret.data()), reinterpret_cast<uint8_t *>(pub.data()),
                                reinterpret_cast<uint8_t *>(seed.data()));
    }
    QByteArray pubBase64() const
    {
        return pub.toBase64();
    }
    QByteArray sign(const QByteArray &message) const
    {
        QByteArray sig(64, 0);
        crypto_ed25519_sign(reinterpret_cast<uint8_t *>(sig.data()), reinterpret_cast<const uint8_t *>(secret.constData()),
                            reinterpret_cast<const uint8_t *>(message.constData()), size_t(message.size()));
        return sig.toBase64();
    }
};

// Records what the updater runs instead of running it.
struct FakeRunner : ProcessRunner {
    struct Call {
        QString program;
        QStringList args;
        QMap<QString, QString> env;
    };
    QList<Call> calls;
    int exitCode = 0;
    bool detachedOk = true;
    void run(const QString &program, const QStringList &args, const QMap<QString, QString> &env, std::function<void(int)> done) override
    {
        calls.append({program, args, env});
        const int code = exitCode;
        QTimer::singleShot(0, [done, code] {
            done(code);
        });
    }
    bool startDetached(const QString &program, const QStringList &args) override
    {
        calls.append({program, args, {}});
        return detachedOk;
    }
};

// A release whose assets are served by `base` under their own names.
QByteArray releaseWith(const QString &version, const QString &base, const QStringList &names)
{
    QStringList assets;
    for (const QString &n : names) {
        assets << QStringLiteral("{\"name\":\"%1\",\"browser_download_url\":\"%2/%1\"}").arg(n, base);
    }
    return QStringLiteral("{\"tag_name\":\"v%1\",\"html_url\":\"https://example.invalid/release\",\"draft\":false,"
                          "\"prerelease\":false,\"assets\":[%2]}")
        .arg(version, assets.join(QLatin1Char(',')))
        .toUtf8();
}

OsRelease fixture(const QString &name)
{
    QFile f(QStringLiteral(SNOWFALL_FIXTURES "/os-release/") + name);
    if (!f.open(QIODevice::ReadOnly)) {
        qFatal("missing fixture %s", qPrintable(name));
    }
    return Update::parseOsRelease(f.readAll());
}

QByteArray sha256Line(const QByteArray &content, const QString &name)
{
    return QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex() + "  " + name.toUtf8() + "\n";
}

Updater::Options testOptions(InstallKind kind, const TestKey &key, const std::shared_ptr<FakeRunner> &runner)
{
    Updater::Options o;
    o.target.kind = kind;
    o.target.os = fixture(QStringLiteral("debian13"));
    o.trustedKeys = {key.pubBase64()};
    o.currentVersion = QStringLiteral("1.4.1");
    o.userInstalled = [] {
        return false;
    };
    o.runner = runner;
    return o;
}

// Serves a signed release of `name` with `content`; `signer` signs SHA256SUMS (another key = a bad signature).
void serveSigned(FakeServer &server, const QString &name, const QByteArray &content, const TestKey &signer)
{
    const QByteArray sums = sha256Line("other", QStringLiteral("other.bin")) + sha256Line(content, name);
    server.routes["/SHA256SUMS"] = {200, sums};
    server.routes["/SHA256SUMS.sig"] = {200, signer.sign(sums) + "\n"};
    server.routes["/" + name.toUtf8()] = {200, content};
}

ReleaseInfo signedRelease(const FakeServer &server, const QString &name)
{
    ReleaseInfo r;
    r.version = QStringLiteral("1.5.0");
    r.packageName = name;
    r.package = QUrl(server.base() + QLatin1Char('/') + name);
    r.checksums = QUrl(server.base() + QStringLiteral("/SHA256SUMS"));
    r.signature = QUrl(server.base() + QStringLiteral("/SHA256SUMS.sig"));
    return r;
}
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

    // --- Release signatures ---------------------------------------------------------------------------------
    void theBuiltInKeyIsTheReleaseKey()
    {
        const QList<QByteArray> keys = Update::trustedReleaseKeys();
        QVERIFY(keys.contains(QByteArrayLiteral("cVSz69z3lRq+v3w490fJaMl9Al1dq/r9Jxmz61w0ZsA=")));
        for (const QByteArray &k : keys) {
            QCOMPARE(QByteArray::fromBase64(k).size(), 32);
        }
    }
#ifndef SNOWFALL_UPDATE_E2E
    // Only the end-to-end test build (CMake SNOWFALL_UPDATE_E2E) reads a key from the environment.
    void aKeyFromTheEnvironmentIsIgnored()
    {
        const QList<QByteArray> builtIn = Update::trustedReleaseKeys();
        const TestKey key;
        qputenv("SNOWFALL_TEST_RELEASE_KEY", key.pubBase64());
        const QList<QByteArray> keys = Update::trustedReleaseKeys();
        qunsetenv("SNOWFALL_TEST_RELEASE_KEY");
        QCOMPARE(keys, builtIn);
        QVERIFY(!Updater::Options::forThisProgram().trustedKeys.contains(key.pubBase64()));
    }
#endif
    void anOpensslSignatureVerifiesAndAFlippedByteDoesNot()
    {
        const QString openssl = QStandardPaths::findExecutable(QStringLiteral("openssl"));
        if (openssl.isEmpty()) {
            QSKIP("openssl is not installed");
        }
        QTemporaryDir dir;
        const QString key = dir.filePath(QStringLiteral("test-only-key.pem")), sums = dir.filePath(QStringLiteral("SHA256SUMS"));
        QCOMPARE(QProcess::execute(openssl, {QStringLiteral("genpkey"), QStringLiteral("-algorithm"), QStringLiteral("ed25519"), QStringLiteral("-out"), key}), 0);
        QFile f(sums);
        QVERIFY(f.open(QIODevice::WriteOnly));
        const QByteArray message = sha256Line("package", QStringLiteral("snowfall_1.5.0_amd64.deb"));
        f.write(message);
        f.close();
        QProcess pub;
        pub.start(openssl, {QStringLiteral("pkey"), QStringLiteral("-in"), key, QStringLiteral("-pubout"), QStringLiteral("-outform"), QStringLiteral("DER")});
        QVERIFY(pub.waitForFinished());
        const QByteArray pubKey = pub.readAllStandardOutput().right(32).toBase64();
        QProcess sign;
        sign.start(openssl, {QStringLiteral("pkeyutl"), QStringLiteral("-sign"), QStringLiteral("-rawin"), QStringLiteral("-inkey"), key, QStringLiteral("-in"), sums});
        QVERIFY(sign.waitForFinished());
        const QByteArray sig = sign.readAllStandardOutput();
        QCOMPARE(sig.size(), 64);
        QVERIFY(Update::verifyReleaseSignature(message, sig.toBase64(), {pubKey}));
        QByteArray flipped = message;
        flipped[5] = char(flipped[5] ^ 0x01);
        QVERIFY(!Update::verifyReleaseSignature(flipped, sig.toBase64(), {pubKey}));
    }
    void aSignatureByAnotherKeyOrOfOtherBytesFails()
    {
        const TestKey key, other;
        const QByteArray message = "abc  snowfall_1.5.0_amd64.deb\n";
        QVERIFY(Update::verifyReleaseSignature(message, key.sign(message), {other.pubBase64(), key.pubBase64()})); // any trusted key
        QVERIFY(!Update::verifyReleaseSignature(message, key.sign(message), {other.pubBase64()}));
        QVERIFY(!Update::verifyReleaseSignature(message + "\n", key.sign(message), {key.pubBase64()}));
        QVERIFY(!Update::verifyReleaseSignature(message, key.sign(message), {}));
    }
    void aMissingOrGarbledSignatureFails()
    {
        const TestKey key;
        const QByteArray message = "sums";
        const QByteArray good = key.sign(message);
        QVERIFY(Update::verifyReleaseSignature(message, good + "\n", {key.pubBase64()})); // the trailing newline is fine
        QVERIFY(!Update::verifyReleaseSignature(message, QByteArray(), {key.pubBase64()}));
        QVERIFY(!Update::verifyReleaseSignature(message, "not a signature!", {key.pubBase64()}));
        QVERIFY(!Update::verifyReleaseSignature(message, QByteArray(63, 'x').toBase64(), {key.pubBase64()}));
        QVERIFY(!Update::verifyReleaseSignature(message, good.left(40) + " " + good.mid(40), {key.pubBase64()}));
        QVERIFY(!Update::verifyReleaseSignature(message, good, {"garbage"}));
    }
    void anUnsignedReleaseOffersOnlyThePageWithTheReason()
    {
        UpdateTarget t{InstallKind::LinuxDeb, fixture(QStringLiteral("debian13")), {}};
        const auto r = Update::parseLatest(releaseWith(QStringLiteral("1.5.0"), QStringLiteral("https://x"),
                                                       {QStringLiteral("snowfall_1.5.0_amd64.deb"), QStringLiteral("SHA256SUMS")}),
                                           t);
        QVERIFY(r);
        QVERIFY(!r->package.isValid());
        QVERIFY(r->pageOnlyReason.contains(QStringLiteral("not signed")));
    }
    void checkOffersTheInstallOnlyWithAValidSignature_data()
    {
        QTest::addColumn<QString>("signature"); // good | foreign | garbage | missing
        QTest::addColumn<bool>("installable");
        QTest::newRow("good") << QStringLiteral("good") << true;
        QTest::newRow("another key") << QStringLiteral("foreign") << false;
        QTest::newRow("garbage") << QStringLiteral("garbage") << false;
        QTest::newRow("listed but not downloadable") << QStringLiteral("missing") << false;
    }
    void checkOffersTheInstallOnlyWithAValidSignature()
    {
        QFETCH(QString, signature);
        QFETCH(bool, installable);
        const TestKey key, foreign;
        FakeServer server;
        const QString name = QStringLiteral("snowfall_99.0.0_amd64.deb");
        serveSigned(server, name, "package", signature == QLatin1String("foreign") ? foreign : key);
        if (signature == QLatin1String("garbage")) {
            server.routes["/SHA256SUMS.sig"] = {200, "%%% not base64 %%%"};
        } else if (signature == QLatin1String("missing")) {
            server.routes.erase("/SHA256SUMS.sig");
        }
        server.routes["/latest"] = {200, releaseWith(QStringLiteral("99.0.0"), server.base(), {name, QStringLiteral("SHA256SUMS"), QStringLiteral("SHA256SUMS.sig")})};
        qputenv("SNOWFALL_UPDATE_URL", (server.base() + QStringLiteral("/latest")).toUtf8());
        auto runner = std::make_shared<FakeRunner>();
        Updater u(testOptions(InstallKind::LinuxDeb, key, runner));
        QSignalSpy available(&u, &Updater::available);
        u.check();
        QVERIFY(available.wait(5000));
        const auto r = available.first().first().value<ReleaseInfo>();
        QCOMPARE(r.package.isValid(), installable);
        QCOMPARE(r.pageOnlyReason.isEmpty(), installable);
        QVERIFY(!u.isBusy());
    }
    void aMatchingHashWithABadSignatureIsNeverInstalled()
    {
        const TestKey key, foreign;
        FakeServer server;
        const QString name = QStringLiteral("snowfall_1.5.0_amd64.deb");
        serveSigned(server, name, "package", foreign);
        auto runner = std::make_shared<FakeRunner>();
        Updater u(testOptions(InstallKind::LinuxDeb, key, runner));
        QSignalSpy failed(&u, &Updater::failed);
        QSignalSpy installed(&u, &Updater::installed);
        u.install(signedRelease(server, name));
        QVERIFY(failed.wait(5000));
        QVERIFY(failed.first().first().toString().contains(QStringLiteral("signature")));
        QVERIFY(runner->calls.isEmpty());
        QCOMPARE(installed.count(), 0);
        QVERIFY(!u.isBusy());
    }
    void aSignedPackageIsInstalledWithItsPackageManager_data()
    {
        QTest::addColumn<int>("kind");
        QTest::addColumn<QString>("name");
        QTest::addColumn<QStringList>("command"); // without the file
        QTest::newRow("deb") << int(InstallKind::LinuxDeb) << QStringLiteral("snowfall_1.5.0_amd64.deb")
                             << QStringList{QStringLiteral("pkexec"), QStringLiteral("apt-get"), QStringLiteral("install"), QStringLiteral("-y")};
        QTest::newRow("dnf") << int(InstallKind::LinuxRpmDnf) << QStringLiteral("snowfall-1.5.0-1.fc43.x86_64.rpm")
                             << QStringList{QStringLiteral("pkexec"), QStringLiteral("dnf"), QStringLiteral("install"), QStringLiteral("-y")};
        QTest::newRow("zypper") << int(InstallKind::LinuxRpmZypper) << QStringLiteral("snowfall-1.5.0-1.tw.x86_64.rpm")
                                << QStringList{QStringLiteral("pkexec"), QStringLiteral("zypper"), QStringLiteral("--non-interactive"), QStringLiteral("install"),
                                               QStringLiteral("--allow-unsigned-rpm")};
        QTest::newRow("pacman") << int(InstallKind::LinuxPacman) << QStringLiteral("snowfall-1.5.0-1-x86_64.pkg.tar.zst")
                                << QStringList{QStringLiteral("pkexec"), QStringLiteral("pacman"), QStringLiteral("-U"), QStringLiteral("--noconfirm")};
    }
    void aSignedPackageIsInstalledWithItsPackageManager()
    {
        QFETCH(int, kind);
        QFETCH(QString, name);
        QFETCH(QStringList, command);
        const TestKey key;
        FakeServer server;
        serveSigned(server, name, "package bytes", key);
        auto runner = std::make_shared<FakeRunner>();
        Updater u(testOptions(InstallKind(kind), key, runner));
        QSignalSpy installed(&u, &Updater::installed);
        u.install(signedRelease(server, name));
        QVERIFY(installed.wait(5000));
        QCOMPARE(runner->calls.size(), 1);
        QStringList ran = QStringList{runner->calls[0].program} + runner->calls[0].args;
        const QString file = ran.takeLast();
        QCOMPARE(ran, command);
        QVERIFY(file.endsWith(QLatin1Char('/') + name));
        QVERIFY(!u.isBusy());
    }
    void aCancelledPasswordPromptIsReported()
    {
        const TestKey key;
        FakeServer server;
        const QString name = QStringLiteral("snowfall-1.5.0-1-x86_64.pkg.tar.zst");
        serveSigned(server, name, "package", key);
        auto runner = std::make_shared<FakeRunner>();
        runner->exitCode = 126;
        Updater u(testOptions(InstallKind::LinuxPacman, key, runner));
        QSignalSpy failed(&u, &Updater::failed);
        u.install(signedRelease(server, name));
        QVERIFY(failed.wait(5000));
        QVERIFY(failed.first().first().toString().contains(QStringLiteral("cancelled")));
    }
    void theWindowsInstallerRunsQuietlyWhenAutomatic()
    {
        const TestKey key;
        FakeServer server;
        const QString name = QStringLiteral("Snowfall-1.5.0-windows-setup.exe");
        serveSigned(server, name, "setup", key);
        auto runner = std::make_shared<FakeRunner>();
        Updater u(testOptions(InstallKind::WindowsInstaller, key, runner));
        QSignalSpy started(&u, &Updater::installStarted);
        u.install(signedRelease(server, name), InstallMode::Automatic);
        QVERIFY(started.wait(5000));
        QCOMPARE(runner->calls.size(), 1);
        QVERIFY(runner->calls[0].program.endsWith(name));
        QVERIFY(runner->calls[0].args.contains(QStringLiteral("/VERYSILENT")));
        auto store = openSettingsStore();
        QCOMPARE(store->value(QStringLiteral("UpdatedNotice"), QString()).toString(), QStringLiteral("1.5.0"));
        store->setValue(QStringLiteral("UpdatedNotice"), QString());
        store->sync();
    }

    // --- Which package fits this system ---------------------------------------------------------------------
    void osReleaseIsParsed()
    {
        const OsRelease os = Update::parseOsRelease("# comment\nNAME=\"KDE neon\"\nID=neon\nID_LIKE=\"ubuntu debian\"\nVERSION_ID='24.04'\n\nbroken line\n");
        QCOMPARE(os.id, QStringLiteral("neon"));
        QCOMPARE(os.idLike, (QStringList{QStringLiteral("ubuntu"), QStringLiteral("debian")}));
        QCOMPARE(os.versionId, QStringLiteral("24.04"));
        QVERIFY(os.isLike(QStringLiteral("debian")));
    }
    void osReleaseCanBeRedirectedForTests()
    {
        const QByteArray saved = qgetenv("SNOWFALL_OS_RELEASE");
        qputenv("SNOWFALL_OS_RELEASE", QByteArray(SNOWFALL_FIXTURES "/os-release/fedora43"));
        QCOMPARE(Update::readOsRelease().id, QStringLiteral("fedora"));
        qputenv("SNOWFALL_OS_RELEASE", saved);
    }
    void thePackageIsChosenPerDistribution_data()
    {
        QTest::addColumn<QString>("os");
        QTest::addColumn<int>("owner");
        QTest::addColumn<int>("kind");
        QTest::addColumn<QString>("asset"); // empty: only the download page
        const int dpkg = int(PackageDb::Dpkg), rpm = int(PackageDb::Rpm), pacman = int(PackageDb::Pacman), none = int(PackageDb::None);
        QTest::newRow("Debian 13") << QStringLiteral("debian13") << dpkg << int(InstallKind::LinuxDeb) << QStringLiteral("snowfall_1.5.0_amd64.deb");
        QTest::newRow("Debian testing") << QStringLiteral("debian-testing") << dpkg << int(InstallKind::LinuxDeb) << QStringLiteral("");
        QTest::newRow("Ubuntu 24.04") << QStringLiteral("ubuntu2404") << dpkg << int(InstallKind::LinuxDeb) << QStringLiteral("snowfall_1.5.0_ubuntu24.04_amd64.deb");
        QTest::newRow("Ubuntu 25.10") << QStringLiteral("ubuntu2510") << dpkg << int(InstallKind::LinuxDeb) << QStringLiteral("snowfall_1.5.0_ubuntu25.10_amd64.deb");
        QTest::newRow("KDE neon") << QStringLiteral("kdeneon") << dpkg << int(InstallKind::LinuxDeb) << QStringLiteral("");
        QTest::newRow("Fedora 43") << QStringLiteral("fedora43") << rpm << int(InstallKind::LinuxRpmDnf) << QStringLiteral("snowfall-1.5.0-1.fc43.x86_64.rpm");
        QTest::newRow("Tumbleweed") << QStringLiteral("tumbleweed") << rpm << int(InstallKind::LinuxRpmZypper) << QStringLiteral("snowfall-1.5.0-1.tw.x86_64.rpm");
        QTest::newRow("Leap") << QStringLiteral("leap") << rpm << int(InstallKind::LinuxRpmZypper) << QStringLiteral("");
        QTest::newRow("Arch") << QStringLiteral("arch") << pacman << int(InstallKind::LinuxPacman) << QStringLiteral("snowfall-1.5.0-1-x86_64.pkg.tar.zst");
        QTest::newRow("EndeavourOS") << QStringLiteral("endeavouros") << pacman << int(InstallKind::LinuxPacman) << QStringLiteral("snowfall-1.5.0-1-x86_64.pkg.tar.zst");
        QTest::newRow("Manjaro") << QStringLiteral("manjaro") << pacman << int(InstallKind::LinuxPacman) << QStringLiteral("");
        QTest::newRow("hand-installed into /usr") << QStringLiteral("debian13") << none << int(InstallKind::Other) << QStringLiteral("");
    }
    void thePackageIsChosenPerDistribution()
    {
        QFETCH(QString, os);
        QFETCH(int, owner);
        QFETCH(int, kind);
        QFETCH(QString, asset);
        const OsRelease release = fixture(os);
        const InstallKind k = Update::linuxInstallKind(QStringLiteral("/usr/bin/snowfall"), false, PackageDb(owner), release);
        QCOMPARE(int(k), kind);
        QCOMPARE(Update::packageName(k, QStringLiteral("1.5.0"), release), asset);
        // The release lists every distribution's file: exactly the chosen one (or none) is offered.
        const QStringList all{QStringLiteral("snowfall_1.5.0_amd64.deb"), QStringLiteral("snowfall_1.5.0_ubuntu24.04_amd64.deb"),
                              QStringLiteral("snowfall_1.5.0_ubuntu25.10_amd64.deb"), QStringLiteral("snowfall-1.5.0-1.fc43.x86_64.rpm"),
                              QStringLiteral("snowfall-1.5.0-1.tw.x86_64.rpm"), QStringLiteral("snowfall-1.5.0-1-x86_64.pkg.tar.zst"),
                              QStringLiteral("Snowfall-1.5.0-x86_64.AppImage"), QStringLiteral("SHA256SUMS"), QStringLiteral("SHA256SUMS.sig")};
        const auto r = Update::parseLatest(releaseWith(QStringLiteral("1.5.0"), QStringLiteral("https://x"), all), UpdateTarget{k, release, {}});
        QVERIFY(r);
        QCOMPARE(r->packageName, asset);
        QCOMPARE(r->package.isValid(), !asset.isEmpty());
        if (asset.isEmpty() && k != InstallKind::Other) {
            QVERIFY(!r->pageOnlyReason.isEmpty());
        }
    }
    void onlyPackagedCopiesUpdateThroughThePackageManager()
    {
        const OsRelease debian = fixture(QStringLiteral("debian13"));
        QCOMPARE(Update::linuxInstallKind(QStringLiteral("/home/me/src/build/bin/snowfall"), false, PackageDb::Dpkg, debian), InstallKind::Other);
        QCOMPARE(Update::linuxInstallKind(QStringLiteral("/tmp/.mount_Snow/usr/bin/snowfall"), true, PackageDb::None, debian), InstallKind::LinuxAppImage);
        QVERIFY(Update::installCommand(InstallKind::LinuxAppImage, QStringLiteral("x")).isEmpty());
        QVERIFY(Update::installCommand(InstallKind::WindowsPortable, QStringLiteral("x")).isEmpty());
    }
    void thePortableWindowsVersionExplainsWhyItOnlyOpensThePage()
    {
        const auto r = Update::parseLatest(releaseJson(QStringLiteral("v1.5.0"), QStringLiteral("https://x")), UpdateTarget{InstallKind::WindowsPortable, {}, {}});
        QVERIFY(r);
        QVERIFY(!r->package.isValid());
        QVERIFY(r->pageOnlyReason.contains(QStringLiteral("portable")));
    }

    // --- AppImage in place ----------------------------------------------------------------------------------
    void anAppImageNamedWithItsVersionIsReplacedUnderTheNewName()
    {
        QTemporaryDir dir;
        const QString old = dir.filePath(QStringLiteral("Snowfall-1.4.1-x86_64.AppImage"));
        QFile f(old);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\necho old\n");
        f.close();
        const TestKey key;
        FakeServer server;
        const QString name = QStringLiteral("Snowfall-1.5.0-x86_64.AppImage");
        const QByteArray fresh = "#!/bin/sh\necho new\n";
        serveSigned(server, name, fresh, key);
        auto runner = std::make_shared<FakeRunner>();
        Updater::Options o = testOptions(InstallKind::LinuxAppImage, key, runner);
        o.target.appImage = old;
        o.userInstalled = [] {
            return true;
        };
        Updater u(o);
        QSignalSpy installed(&u, &Updater::installed);
        u.install(signedRelease(server, name));
        QVERIFY(installed.wait(5000));
        const QString target = dir.filePath(name);
        QFile n(target);
        QVERIFY(n.open(QIODevice::ReadOnly));
        QCOMPARE(n.readAll(), fresh);
#ifndef Q_OS_WIN
        QVERIFY(QFileInfo(target).permissions() & QFileDevice::ExeOwner);
#endif
        QVERIFY(!QFileInfo::exists(old));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden), QStringList{name}); // no .part left
        // install-user runs again from the new file, with its own AppImage variables.
        QCOMPARE(runner->calls.size(), 1);
        QCOMPARE(runner->calls[0].program, target);
        QCOMPARE(runner->calls[0].args, (QStringList{QStringLiteral("install-user"), QStringLiteral("--yes")}));
        QCOMPARE(runner->calls[0].env.value(QStringLiteral("APPIMAGE")), target);
        QVERIFY(runner->calls[0].env.contains(QStringLiteral("APPDIR")) && runner->calls[0].env.value(QStringLiteral("APPDIR")).isEmpty());
    }
    void anAppImageWithAPlainNameIsReplacedInPlace()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("Snowfall.AppImage"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("old");
        f.close();
        const TestKey key;
        FakeServer server;
        const QString name = QStringLiteral("Snowfall-1.5.0-x86_64.AppImage");
        serveSigned(server, name, "#!/bin/sh\necho new\n", key);
        auto runner = std::make_shared<FakeRunner>();
        Updater::Options o = testOptions(InstallKind::LinuxAppImage, key, runner);
        o.target.appImage = path;
        Updater u(o);
        QSignalSpy installed(&u, &Updater::installed);
        u.install(signedRelease(server, name));
        QVERIFY(installed.wait(5000));
        QFile n(path);
        QVERIFY(n.open(QIODevice::ReadOnly));
        QCOMPARE(n.readAll(), QByteArray("#!/bin/sh\necho new\n"));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden), QStringList{QStringLiteral("Snowfall.AppImage")});
        QVERIFY(runner->calls.isEmpty()); // install-user was never done: nothing to refresh
    }
    void aFailedInstallUserKeepsTheOldAppImage()
    {
        QTemporaryDir dir;
        const QString old = dir.filePath(QStringLiteral("Snowfall-1.4.1-x86_64.AppImage"));
        QFile f(old);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("old");
        f.close();
        const TestKey key;
        FakeServer server;
        const QString name = QStringLiteral("Snowfall-1.5.0-x86_64.AppImage");
        serveSigned(server, name, "new", key);
        auto runner = std::make_shared<FakeRunner>();
        runner->exitCode = 2;
        Updater::Options o = testOptions(InstallKind::LinuxAppImage, key, runner);
        o.target.appImage = old;
        o.userInstalled = [] {
            return true;
        };
        Updater u(o);
        QSignalSpy failed(&u, &Updater::failed);
        u.install(signedRelease(server, name));
        QVERIFY(failed.wait(5000));
        QVERIFY(QFileInfo::exists(old));
        QVERIFY(QFileInfo::exists(dir.filePath(name)));
        QVERIFY(failed.first().first().toString().contains(QStringLiteral("install-user")));
        QVERIFY(!u.isBusy());
    }
    void aBadAppImageDownloadLeavesTheOldFileAlone()
    {
        QTemporaryDir dir;
        const QString old = dir.filePath(QStringLiteral("Snowfall-1.4.1-x86_64.AppImage"));
        QFile f(old);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("old");
        f.close();
        const TestKey key;
        FakeServer server;
        const QString name = QStringLiteral("Snowfall-1.5.0-x86_64.AppImage");
        serveSigned(server, name, "new", key);
        server.routes["/" + name.toUtf8()] = {200, "tampered"};
        auto runner = std::make_shared<FakeRunner>();
        Updater::Options o = testOptions(InstallKind::LinuxAppImage, key, runner);
        o.target.appImage = old;
        Updater u(o);
        QSignalSpy failed(&u, &Updater::failed);
        u.install(signedRelease(server, name));
        QVERIFY(failed.wait(5000));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden), QStringList{QStringLiteral("Snowfall-1.4.1-x86_64.AppImage")});
    }
    void aReadOnlyAppImageOffersOnlyThePage()
    {
#ifdef Q_OS_WIN
        QSKIP("POSIX folder permissions");
#endif
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("Snowfall-1.4.1-x86_64.AppImage"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        const QByteArray json = releaseWith(QStringLiteral("1.5.0"), QStringLiteral("https://x"),
                                            {QStringLiteral("Snowfall-1.5.0-x86_64.AppImage"), QStringLiteral("SHA256SUMS"), QStringLiteral("SHA256SUMS.sig")});
        const auto writable = Update::parseLatest(json, UpdateTarget{InstallKind::LinuxAppImage, {}, path});
        QVERIFY(writable && writable->package.isValid());
        QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner);
        const auto readOnly = Update::parseLatest(json, UpdateTarget{InstallKind::LinuxAppImage, {}, path});
        QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QVERIFY(readOnly);
        QVERIFY(!readOnly->package.isValid());
        QVERIFY(readOnly->pageOnlyReason.contains(QStringLiteral("not writable")));
    }

    // --- AutoInstallUpdates ---------------------------------------------------------------------------------
    void automaticInstallOnlyWhereNoPasswordIsNeeded_data()
    {
        QTest::addColumn<int>("kind");
        QTest::addColumn<bool>("expected");
        QTest::newRow("Windows installer") << int(InstallKind::WindowsInstaller) << true;
        QTest::newRow("AppImage") << int(InstallKind::LinuxAppImage) << true;
        QTest::newRow("Windows portable") << int(InstallKind::WindowsPortable) << false;
        QTest::newRow("deb") << int(InstallKind::LinuxDeb) << false;
        QTest::newRow("dnf") << int(InstallKind::LinuxRpmDnf) << false;
        QTest::newRow("zypper") << int(InstallKind::LinuxRpmZypper) << false;
        QTest::newRow("pacman") << int(InstallKind::LinuxPacman) << false;
        QTest::newRow("dev build") << int(InstallKind::Other) << false;
    }
    void automaticInstallOnlyWhereNoPasswordIsNeeded()
    {
        QFETCH(int, kind);
        QFETCH(bool, expected);
        ReleaseInfo installable;
        installable.package = QUrl(QStringLiteral("https://x/pkg"));
        Settings on;
        on.autoInstallUpdates = true;
        QCOMPARE(Update::shouldInstallAutomatically(on, InstallKind(kind), installable), expected);
        QVERIFY(!Update::shouldInstallAutomatically(Settings(), InstallKind(kind), installable)); // off by default
        Settings noChecks = on;
        noChecks.checkUpdates = false;
        QVERIFY(!Update::shouldInstallAutomatically(noChecks, InstallKind(kind), installable));
        QVERIFY(!Update::shouldInstallAutomatically(on, InstallKind(kind), ReleaseInfo())); // page only: never
    }
};

QTEST_GUILESS_MAIN(TestUpdater)
#include "test_updater.moc"
