#include "settings.h"
#ifndef Q_OS_WIN
#include "kconfigstore.h"
#endif
#include "qsettingsstore.h"

#ifndef Q_OS_WIN
#include <KConfig>
#include <KConfigGroup>
#endif
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace Snowfall;

class TestSettings : public QObject
{
    Q_OBJECT
private Q_SLOTS:
#ifndef Q_OS_WIN
    void missingConfigGivesDefaults()
    {
        QTemporaryDir dir;
        KConfig cfg(dir.filePath(QStringLiteral("snowfallrc")), KConfig::SimpleConfig);
        Settings s;
        s.load(KConfigStore(cfg.group(configGroupName())));
        QCOMPARE(s, Settings());
    }
    void saveThenLoadRoundTrips()
    {
        QTemporaryDir dir;
        KConfig cfg(dir.filePath(QStringLiteral("snowfallrc")), KConfig::SimpleConfig);
        Settings s;
        s.density = 200;
        s.windStrength = 80;
        s.accumulateMode = AccumulateMode::InactiveOnly;
        s.layer = SnowLayer::BehindWindows;
        s.colorMode = ColorMode::Multicolor;
        s.flakeColor = 0xC6FF3D;
        s.brightness = 1.6;
        s.glow = 0.7;
        s.pulseDepth = 0.9;
        s.pulseSpeed = 1.0;
        s.pulseSync = PulseSync::Wave;
        s.motion = Motion::Hover;
        s.theme = Theme::Dark;
        s.language = Language::Ukrainian;
        KConfigStore g(cfg.group(configGroupName()));
        s.save(g);
        g.sync();
        KConfig again(dir.filePath(QStringLiteral("snowfallrc")), KConfig::SimpleConfig);
        Settings l;
        l.load(KConfigStore(again.group(configGroupName())));
        QCOMPARE(l, s);
    }
    void outOfRangeValuesAreClamped()
    {
        QTemporaryDir dir;
        KConfig cfg(dir.filePath(QStringLiteral("snowfallrc")), KConfig::SimpleConfig);
        KConfigGroup g = cfg.group(configGroupName());
        g.writeEntry("Density", 99999.0);
        g.writeEntry("WindGustiness", -3.0);
        g.writeEntry("AccumulateMode", 42);
        g.writeEntry("Language", 7);
        Settings s;
        s.load(KConfigStore(g));
        QCOMPARE(s.density, 500.0);
        QCOMPARE(s.windGustiness, 0.0);
        QCOMPARE(s.accumulateMode, AccumulateMode::AllWindows);
        QCOMPARE(s.language, Language::English);
    }
    void effectsDefaultToPlainWhiteSnow()
    {
        // A 1.5 config has none of the effect keys: it must keep looking and moving exactly as before.
        const Settings d;
        QCOMPARE(d.colorMode, ColorMode::Single);
        QCOMPARE(d.flakeColor, 0xFFFFFFu);
        QCOMPARE(d.brightness, 1.0);
        QCOMPARE(d.glow, 0.0);
        QCOMPARE(d.pulseDepth, 0.0);
        QCOMPARE(d.motion, Motion::Fall);
    }
    void colorIsStoredAsHexText()
    {
        QTemporaryDir dir;
        KConfig cfg(dir.filePath(QStringLiteral("snowfallrc")), KConfig::SimpleConfig);
        KConfigStore g(cfg.group(configGroupName()));
        Settings s;
        s.flakeColor = 0x0A0bC6;
        s.save(g);
        QCOMPARE(cfg.group(configGroupName()).readEntry("FlakeColor", QString()), QStringLiteral("#0A0BC6"));
    }
    void badEffectValuesFallBack_data()
    {
        QTest::addColumn<QString>("color");
        QTest::addColumn<unsigned>("expected");
        QTest::newRow("no hash") << QStringLiteral("ff8cc6") << 0xFF8CC6u;
        QTest::newRow("lower case") << QStringLiteral("#c6ff3d") << 0xC6FF3Du;
        QTest::newRow("short") << QStringLiteral("#fff") << 0xFFFFFFu;
        QTest::newRow("not hex") << QStringLiteral("#zzzzzz") << 0xFFFFFFu;
        QTest::newRow("name") << QStringLiteral("pink") << 0xFFFFFFu;
        QTest::newRow("empty") << QString() << 0xFFFFFFu;
    }
    void badEffectValuesFallBack()
    {
        QFETCH(QString, color);
        QFETCH(unsigned, expected);
        QTemporaryDir dir;
        KConfig cfg(dir.filePath(QStringLiteral("snowfallrc")), KConfig::SimpleConfig);
        KConfigGroup g = cfg.group(configGroupName());
        g.writeEntry("FlakeColor", color);
        g.writeEntry("Glow", 7.0);
        g.writeEntry("Brightness", -1.0);
        g.writeEntry("PulseSync", 9);
        g.writeEntry("Motion", -2);
        g.writeEntry("ColorMode", 5);
        Settings s;
        s.load(KConfigStore(g));
        QCOMPARE(s.flakeColor, expected);
        QCOMPARE(s.glow, 1.0);
        QCOMPARE(s.brightness, 0.3);
        QCOMPARE(s.pulseSync, PulseSync::Random);
        QCOMPARE(s.motion, Motion::Fall);
        QCOMPARE(s.colorMode, ColorMode::Single);
    }
    void migrationStampsVersionAndKeepsUserValues()
    {
        QTemporaryDir dir;
        KConfig cfg(dir.filePath(QStringLiteral("snowfallrc")), KConfig::SimpleConfig);
        KConfigGroup g = cfg.group(configGroupName());
        g.writeEntry("Density", 250.0); // a v0 config: no ConfigVersion key
        KConfigStore st(g);
        QVERIFY(Settings::migrate(st));
        QCOMPARE(g.readEntry("ConfigVersion", 0), Settings::CurrentConfigVersion);
        QCOMPARE(g.readEntry("Density", 0.0), 250.0);
        QVERIFY(!Settings::migrate(st)); // idempotent
    }
    void newKeysGetDefaultsWithoutOverwritingOldOnes()
    {
        QTemporaryDir dir;
        KConfig cfg(dir.filePath(QStringLiteral("snowfallrc")), KConfig::SimpleConfig);
        KConfigGroup g = cfg.group(configGroupName());
        g.writeEntry("FallSpeed", 2.0);
        Settings s;
        s.load(KConfigStore(g));
        QCOMPARE(s.fallSpeed, 2.0);
        QCOMPARE(s.maxDriftHeight, Settings().maxDriftHeight);
    }
#endif
    // Automatic installs stay off unless the person turns them on; a garbled value never turns them on.
    void autoInstallUpdatesIsOffByDefaultAndOnlyAClearYesTurnsItOn()
    {
        QCOMPARE(Settings().autoInstallUpdates, false);
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("snowfall.ini"));
        {
            QSettingsStore st(path);
            Settings s;
            s.autoInstallUpdates = true;
            s.save(st);
            st.sync();
        }
        {
            QSettingsStore st(path);
            Settings l;
            l.load(st);
            QCOMPARE(l.autoInstallUpdates, true);
            st.setValue(QStringLiteral("AutoInstallUpdates"), QStringLiteral("maybe"));
            st.sync();
        }
        QSettingsStore again(path);
        Settings garbled;
        garbled.load(again);
        QCOMPARE(garbled.autoInstallUpdates, false);
    }
    // The Windows version keeps the same keys in an INI file (QSettings).
    void iniStoreRoundTripsAllValues()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("snowfall.ini"));
        Settings s;
        s.density = 333;
        s.groundEnabled = false;
        s.accumulateMode = AccumulateMode::ActiveOnly;
        s.theme = Theme::Light;
        s.language = Language::English;
        s.flakeColor = 0xFF8CC6;
        s.glow = 0.4;
        s.pulseSync = PulseSync::Together;
        s.motion = Motion::Hover;
        {
            QSettingsStore st(path);
            s.save(st);
            st.sync();
        }
        QSettingsStore again(path);
        Settings l;
        l.load(again);
        QCOMPARE(l, s);
    }
    void iniStoreMigratesAndClampsLikeKConfig()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("snowfall.ini"));
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[General]\nDensity=99999\nGroundEnabled=false\n"); // a hand-edited v0 file
        }
        QSettingsStore st(path);
        QVERIFY(Settings::migrate(st));
        QVERIFY(!Settings::migrate(st));
        Settings s;
        s.load(st);
        QCOMPARE(s.density, 500.0);
        QCOMPARE(s.groundEnabled, false);
    }
};

QTEST_GUILESS_MAIN(TestSettings)
#include "test_settings.moc"
