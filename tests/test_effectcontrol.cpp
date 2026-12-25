// EffectControl against a fake org.kde.KWin on a private D-Bus (ctest runs it under dbus-run-session).
// The fake mirrors KWin 6.3's real interface: listOfEffects/loadedEffects are *properties*, not methods.
#include "effectcontrol.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDBusConnection>
#include <QDir>
#include <QTest>

using namespace Snowfall;

class FakeEffects : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.Effects")
    Q_PROPERTY(QStringList listOfEffects READ listOfEffects)
    Q_PROPERTY(QStringList loadedEffects READ loadedEffects)
public:
    QStringList available{QStringLiteral("blur"), QStringLiteral("snowfall")};
    QStringList loaded;
    int reconfigured = 0;
    QStringList listOfEffects() const
    {
        return available;
    }
    QStringList loadedEffects() const
    {
        return loaded;
    }
public Q_SLOTS:
    bool isEffectLoaded(const QString &name) const
    {
        return loaded.contains(name);
    }
    bool loadEffect(const QString &name)
    {
        if (!available.contains(name) || loaded.contains(name)) {
            return false;
        }
        loaded << name;
        return true;
    }
    void unloadEffect(const QString &name)
    {
        loaded.removeAll(name);
    }
    void reconfigureEffect(const QString &)
    {
        ++reconfigured;
    }
};

class TestEffectControl : public QObject
{
    Q_OBJECT
    FakeEffects m_fake;

    static bool persisted()
    {
        auto cfg = KSharedConfig::openConfig(QStringLiteral("kwinrc"), KConfig::NoGlobals);
        cfg->reparseConfiguration();
        return cfg->group(QStringLiteral("Plugins")).readEntry("snowfallEnabled", false);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(qEnvironmentVariable("XDG_CONFIG_HOME").contains(QStringLiteral("test-config")));
        QDir().mkpath(qEnvironmentVariable("XDG_CONFIG_HOME"));
        auto bus = QDBusConnection::sessionBus();
        QVERIFY2(bus.isConnected(), "run under dbus-run-session");
        QVERIFY(bus.registerService(QStringLiteral("org.kde.KWin")));
        QVERIFY(bus.registerObject(QStringLiteral("/Effects"), &m_fake,
                                   QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportAllSlots
                                       | QDBusConnection::ExportAllProperties));
    }
    void init()
    {
        m_fake.available = {QStringLiteral("blur"), QStringLiteral("snowfall")};
        m_fake.loaded.clear();
    }
    void availableWhenKWinListsTheEffect()
    {
        EffectControl c;
        QVERIFY(c.isAvailable());
        QVERIFY2(c.lastError().isEmpty(), qPrintable(c.lastError()));
    }
    void notAvailableWhenKWinDoesNotKnowIt()
    {
        m_fake.available = {QStringLiteral("blur")};
        EffectControl c;
        QVERIFY(!c.isAvailable());
        QVERIFY(c.lastError().isEmpty()); // KWin answered: it is "not installed", not an error
    }
    void enablingLoadsAndPersists()
    {
        EffectControl c;
        QVERIFY(c.setEnabled(true));
        QVERIFY(c.isLoaded());
        QVERIFY(persisted());
    }
    void disablingUnloadsAndPersists()
    {
        m_fake.loaded = {QStringLiteral("snowfall")};
        EffectControl c;
        QVERIFY(c.setEnabled(false));
        QVERIFY(!c.isLoaded());
        QVERIFY(!persisted());
    }
    void bridgeIdIsUsedWhenKWinKnowsIt()
    {
        m_fake.available = {QStringLiteral("snowfall"), QStringLiteral("snowfall_live")};
        EffectControl c;
        QCOMPARE(c.effectId(), QStringLiteral("snowfall_live"));
        QVERIFY(c.setEnabled(true));
        QVERIFY(m_fake.loaded.contains(QStringLiteral("snowfall_live")));
        QVERIFY(!m_fake.loaded.contains(QStringLiteral("snowfall")));
        QVERIFY(c.isLoaded());
    }
    void normalIdWithoutBridge()
    {
        EffectControl c;
        QCOMPARE(c.effectId(), QStringLiteral("snowfall"));
    }
    void restartReloadsTheEffect()
    {
        m_fake.loaded = {QStringLiteral("snowfall")};
        EffectControl c;
        QVERIFY(c.restart());
        QVERIFY(c.isLoaded());
    }
    void restartFailsWhenKWinCannotLoadIt()
    {
        m_fake.loaded = {QStringLiteral("snowfall")};
        m_fake.available = {};
        EffectControl c;
        QVERIFY(!c.restart());
        QVERIFY(!c.lastError().isEmpty());
    }
    void enablingAnUnknownEffectFailsWithAMessage()
    {
        m_fake.available = {};
        EffectControl c;
        QVERIFY(!c.setEnabled(true));
        QVERIFY(!c.lastError().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestEffectControl)
#include "test_effectcontrol.moc"
