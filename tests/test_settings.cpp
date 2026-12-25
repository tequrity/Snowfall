#include "settings.h"

#include <KConfig>
#include <KConfigGroup>
#include <QTemporaryDir>
#include <QTest>

using namespace Snowfall;

class TestSettings : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void missingConfigGivesDefaults()
    {
        QTemporaryDir dir;
        KConfig cfg(dir.filePath(QStringLiteral("snowfallrc")), KConfig::SimpleConfig);
        Settings s;
        s.load(cfg.group(configGroupName()));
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
        s.theme = Theme::Dark;
        KConfigGroup g = cfg.group(configGroupName());
        s.save(g);
        cfg.sync();
        KConfig again(dir.filePath(QStringLiteral("snowfallrc")), KConfig::SimpleConfig);
        Settings l;
        l.load(again.group(configGroupName()));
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
        Settings s;
        s.load(g);
        QCOMPARE(s.density, 500.0);
        QCOMPARE(s.windGustiness, 0.0);
        QCOMPARE(s.accumulateMode, AccumulateMode::AllWindows);
    }
    void migrationStampsVersionAndKeepsUserValues()
    {
        QTemporaryDir dir;
        KConfig cfg(dir.filePath(QStringLiteral("snowfallrc")), KConfig::SimpleConfig);
        KConfigGroup g = cfg.group(configGroupName());
        g.writeEntry("Density", 250.0); // a v0 config: no ConfigVersion key
        QVERIFY(Settings::migrate(g));
        QCOMPARE(g.readEntry("ConfigVersion", 0), Settings::CurrentConfigVersion);
        QCOMPARE(g.readEntry("Density", 0.0), 250.0);
        QVERIFY(!Settings::migrate(g)); // idempotent
    }
    void newKeysGetDefaultsWithoutOverwritingOldOnes()
    {
        QTemporaryDir dir;
        KConfig cfg(dir.filePath(QStringLiteral("snowfallrc")), KConfig::SimpleConfig);
        KConfigGroup g = cfg.group(configGroupName());
        g.writeEntry("FallSpeed", 2.0);
        Settings s;
        s.load(g);
        QCOMPARE(s.fallSpeed, 2.0);
        QCOMPARE(s.maxDriftHeight, Settings().maxDriftHeight);
    }
};

QTEST_GUILESS_MAIN(TestSettings)
#include "test_settings.moc"
