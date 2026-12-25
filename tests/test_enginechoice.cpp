// Linux: which engine draws the snow (the KWin effect on Plasma, the overlay daemon elsewhere), and the autostart
// entry of the daemon.
#include "autostart.h"
#include "enginechoice.h"

#include <QFile>
#include <QStandardPaths>
#include <QTest>

using namespace Snowfall;

class TestEngineChoice : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void plasmaWithAUsableEffectKeepsTheEffect()
    {
        QCOMPARE(chooseEngine({QString(), true, true, true}), EngineKind::KWinEffect);
    }
    void plasmaWithoutTheEffectUsesTheOverlay()
    {
        QCOMPARE(chooseEngine({QString(), true, false, false}), EngineKind::Overlay);
    }
    void effectThatKWinCannotLoadUsesTheOverlay()
    {
        // e.g. built for another KWin version, or no OpenGL compositing
        QCOMPARE(chooseEngine({QString(), true, true, false}), EngineKind::Overlay);
    }
    void otherDesktopsUseTheOverlay()
    {
        QCOMPARE(chooseEngine({QString(), false, false, false}), EngineKind::Overlay);
        QCOMPARE(chooseEngine({QString(), false, true, true}), EngineKind::Overlay); // stale bus answer outside Plasma
    }
    void environmentForcesTheEngine()
    {
        QCOMPARE(chooseEngine({QStringLiteral("overlay"), true, true, true}), EngineKind::Overlay);
        QCOMPARE(chooseEngine({QStringLiteral("kwin-effect"), false, false, false}), EngineKind::KWinEffect);
        QCOMPARE(chooseEngine({QStringLiteral("nonsense"), false, false, false}), EngineKind::Overlay);
    }
    void forcedChoiceSkipsKWin()
    {
        qputenv("SNOWFALL_ENGINE", "overlay");
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        const EngineFacts f = probeEngineFacts();
        QVERIFY(engineForced());
        QVERIFY(!f.effectKnown); // KWin was not asked
        QCOMPARE(chooseEngine(f), EngineKind::Overlay);
        qunsetenv("SNOWFALL_ENGINE");
    }
    void nonKdeSessionDoesNotAskKWin()
    {
        qunsetenv("SNOWFALL_ENGINE");
        qputenv("XDG_CURRENT_DESKTOP", "ubuntu:GNOME");
        const EngineFacts f = probeEngineFacts();
        QVERIFY(!f.kdeSession);
        QCOMPARE(chooseEngine(f), EngineKind::Overlay);
    }
    void kdeSessionWithoutKWinOnTheBusUsesTheOverlay()
    {
        qunsetenv("SNOWFALL_ENGINE");
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        const EngineFacts f = probeEngineFacts(); // the test bus does not exist
        QVERIFY(f.kdeSession);
        QVERIFY(!f.effectKnown);
        QCOMPARE(chooseEngine(f), EngineKind::Overlay);
    }
    void autostartEntryRunsTheDaemonInTheBackground()
    {
        Autostart::setEnabled(false);
        QVERIFY(!Autostart::isEnabled());
        Autostart::setEnabled(true);
        QVERIFY(Autostart::isEnabled());
        const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
            + QStringLiteral("/autostart/org.tequrity.snowfall.desktop");
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray text = f.readAll();
        QVERIFY(text.contains("Exec="));
        QVERIFY(text.contains(" daemon --background\n"));
        QVERIFY(text.contains("Type=Application"));
        f.close();
        Autostart::setEnabled(false);
        QVERIFY(!QFile::exists(path));
    }
    void autostartQuotesPathsWithSpaces()
    {
        qputenv("APPIMAGE", "/home/someone/My Apps/Snowfall.AppImage");
        QCOMPARE(Autostart::command(), QStringLiteral("\"/home/someone/My Apps/Snowfall.AppImage\" daemon --background"));
        qunsetenv("APPIMAGE");
    }
};

QTEST_GUILESS_MAIN(TestEngineChoice)
#include "test_enginechoice.moc"
