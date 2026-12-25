#include "simulation.h"

#include <QTest>

using namespace Snowfall;

namespace
{
ScreenInfo screen(double x, double w, double h)
{
    ScreenInfo s;
    s.geometry = {x, 0, w, h};
    s.groundY = h - 40;
    return s;
}

Settings denseSettings()
{
    Settings s;
    s.density = 400;
    s.windStrength = 0;
    s.windGustiness = 0;
    s.meltRate = 0;
    s.maxDriftHeight = 120;
    return s;
}

void run(Simulation &sim, double seconds)
{
    for (double t = 0; t < seconds; t += 1.0 / 120.0) {
        sim.step(1.0 / 120.0);
    }
}
} // namespace

class TestSimulation : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void poolSizeFollowsDensityAndScreenArea()
    {
        Simulation sim(1);
        Settings s;
        s.density = 100;
        sim.configure(s);
        sim.setScreens({screen(0, 1000, 1000), screen(1000, 2000, 1000)});
        QCOMPARE(sim.stats().flakes, 300);
    }
    void snowLandsOnAnUncoveredWindowTop()
    {
        Simulation sim(2);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1200, 900)});
        sim.setWindows({{1, {200, 300, 600, 400}, true, true}});
        run(sim, 30);
        QVERIFY(sim.drift(1)->totalVolume() > 0);
    }
    void windowAtTheTopOfTheScreenGetsNoDrift()
    {
        Simulation sim(2);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1200, 900)});
        sim.setWindows({{1, {0, 0, 1200, 860}, true, true}}); // maximized: no room above for snow
        run(sim, 30);
        QVERIFY(sim.drift(1)->empty());
    }
    void maximizingAWindowRemovesItsDrift()
    {
        Simulation sim(2);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1200, 900)});
        sim.setWindows({{1, {200, 300, 600, 400}, true, true}});
        run(sim, 30);
        QVERIFY(!sim.drift(1)->empty());
        sim.setWindows({{1, {0, 0, 1200, 860}, true, true}});
        QVERIFY(sim.drift(1)->empty());
    }
    void windowThatDoesNotCollectStaysClean()
    {
        Simulation sim(3);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1200, 900)});
        sim.setWindows({{1, {200, 300, 600, 400}, false, true}});
        run(sim, 30);
        QVERIFY(sim.drift(1)->empty());
    }
    void coveredPartOfTheEdgeGetsNoSnow()
    {
        Simulation sim(4);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1200, 900)});
        // Window 2 lies above window 1 and covers the right half of its top edge.
        sim.setWindows({{1, {200, 300, 600, 400}, true, true}, {2, {500, 200, 500, 300}, true, true}});
        const auto vis = sim.visibleTopEdge(1);
        QCOMPARE(vis.size(), size_t(1));
        QCOMPARE(vis[0].left, 200.0);
        QCOMPARE(vis[0].right, 500.0);
        run(sim, 30);
        const Drift *d = sim.drift(1);
        // Right part of window 1 (x 300..600 local -> global 500..800) is under window 2.
        // Settling may creep a few columns under the border; nothing lands further in.
        for (double x = 380; x < 600; x += 2) {
            QVERIFY2(d->heightAt(x) < 0.01, qPrintable(QString::number(x)));
        }
        QVERIFY(d->heightAt(150) > 0);
    }
    void fullyCoveredWindowHasNoVisibleEdge()
    {
        Simulation sim(5);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1200, 900)});
        sim.setWindows({{1, {300, 300, 200, 200}, true, true}, {2, {100, 100, 800, 600}, true, true}});
        QVERIFY(sim.visibleTopEdge(1).empty());
    }
    void windowBelowAnotherOnlyByStackingOrderIsCovered()
    {
        Simulation sim(6);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1200, 900)});
        // Same rects, reversed stacking: the top one is covered only when it is below.
        sim.setWindows({{2, {100, 100, 800, 600}, true, true}, {1, {300, 300, 200, 200}, true, true}});
        QCOMPARE(sim.visibleTopEdge(1).size(), size_t(1));
    }
    void groundCollectsSnowWhenEnabled()
    {
        Simulation sim(7);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1200, 900)});
        run(sim, 30);
        QVERIFY(sim.ground(0)->totalVolume() > 0);
    }
    void groundSnowStaysWithinThePanelWidth()
    {
        Simulation sim(17);
        sim.configure(denseSettings());
        ScreenInfo sc = screen(0, 1200, 900);
        sc.groundLeft = 300;
        sc.groundRight = 900;
        sim.setScreens({sc});
        run(sim, 30);
        const Drift *g = sim.ground(0);
        QCOMPARE(g->width(), 600.0);
        QVERIFY(g->totalVolume() > 0);
    }
    void groundFollowsThePanelWhenItMoves()
    {
        Simulation sim(18);
        sim.configure(denseSettings());
        ScreenInfo sc = screen(0, 1200, 900);
        sim.setScreens({sc});
        sc.groundY = 852; // panel floated up a little
        sc.groundLeft = 8;
        sc.groundRight = 1192;
        sim.setScreens({sc});
        QCOMPARE(sim.screens()[0].groundY, 852.0);
        QCOMPARE(sim.ground(0)->width(), 1184.0);
    }
    void groundStaysCleanWhenDisabled()
    {
        Simulation sim(8);
        Settings s = denseSettings();
        s.groundEnabled = false;
        sim.configure(s);
        sim.setScreens({screen(0, 1200, 900)});
        run(sim, 30);
        QVERIFY(sim.ground(0)->empty());
    }
    void hiddenScreenGetsNoGroundSnow()
    {
        Simulation sim(9);
        sim.configure(denseSettings());
        ScreenInfo sc = screen(0, 1200, 900);
        sc.hidden = true;
        sim.setScreens({sc});
        run(sim, 30);
        QVERIFY(sim.ground(0)->empty());
    }
    void driftNeverExceedsMaxHeight()
    {
        Simulation sim(10);
        Settings s = denseSettings();
        s.accumulation = 5;
        s.maxDriftHeight = 8;
        sim.configure(s);
        sim.setScreens({screen(0, 1200, 900)});
        sim.setWindows({{1, {200, 300, 600, 400}, true, true}});
        run(sim, 60);
        QVERIFY(sim.drift(1)->maxHeight() <= 8.0 + 1e-6);
    }
    void meltingEventuallyClearsDrifts()
    {
        Simulation sim(11);
        Settings s = denseSettings();
        sim.configure(s);
        sim.setScreens({screen(0, 1200, 900)});
        sim.setWindows({{1, {200, 300, 600, 400}, true, true}});
        run(sim, 20);
        QVERIFY(!sim.drift(1)->empty());
        s.meltRate = 60;
        s.accumulation = 0;
        sim.configure(s);
        run(sim, 120);
        QVERIFY(sim.drift(1)->empty());
    }
    void shakingAWindowThrowsItsSnowOff()
    {
        Simulation sim(12);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1600, 900)});
        sim.setWindows({{1, {400, 300, 600, 400}, true, true}});
        run(sim, 30);
        const double before = sim.drift(1)->totalVolume();
        QVERIFY(before > 0);
        Settings s = denseSettings();
        s.accumulation = 0; // only test removal
        sim.configure(s);
        const double dt = 1.0 / 120.0;
        for (double t = 0; t < 1.0; t += dt) {
            const double x = 400 + 80 * std::sin(2 * M_PI * 5 * t);
            sim.setWindows({{1, {x, 300, 600, 400}, true, true}});
            sim.step(dt);
        }
        QVERIFY(sim.drift(1)->totalVolume() < before * 0.2);
        QVERIFY(sim.stats().loose > 0);
    }
    void shakenSnowIsFinePowderNotBigFlakes()
    {
        Simulation sim(12);
        Settings s = denseSettings();
        sim.configure(s);
        sim.setScreens({screen(0, 1600, 900)});
        sim.setWindows({{1, {400, 300, 600, 400}, true, true}});
        run(sim, 30);
        // typical size of the regular flakes around
        double sum = 0;
        int n = 0;
        for (const Flake &f : sim.flakes()) {
            if (!f.loose) {
                sum += f.r;
                ++n;
            }
        }
        const double typical = sum / n;
        sim.shakeAll();
        double looseSum = 0;
        int loose = 0;
        double biggest = 0;
        for (const Flake &f : sim.flakes()) {
            if (f.loose) {
                looseSum += f.r;
                biggest = std::max(biggest, f.r);
                ++loose;
            }
        }
        QVERIFY(loose > 50);
        QVERIFY2(looseSum / loose <= typical, qPrintable(QStringLiteral("shaken %1 vs falling %2").arg(looseSum / loose).arg(typical)));
        QVERIFY(biggest <= 2.6 * s.flakeSize); // an occasional small clump, never a big flake
        // clumps break apart in the air: after a moment there are no clumps left
        run(sim, 0.6);
        for (const Flake &f : sim.flakes()) {
            if (f.loose) {
                QVERIFY(f.r <= 1.6 * s.flakeSize);
            }
        }
    }
    void gentleDragKeepsSnowOnTheWindow()
    {
        Simulation sim(13);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1600, 900)});
        sim.setWindows({{1, {100, 300, 600, 400}, true, true}});
        run(sim, 30);
        const double before = sim.drift(1)->totalVolume();
        Settings s = denseSettings();
        s.accumulation = 0;
        sim.configure(s);
        const double dt = 1.0 / 120.0;
        for (double t = 0; t < 2.0; t += dt) {
            const double x = 100 + (t < 0.5 ? 200 * t * t : 50 + 200 * (t - 0.5)); // smooth 200 px/s
            sim.setWindows({{1, {x, 300, 600, 400}, true, true}});
            sim.step(dt);
        }
        QVERIFY(sim.drift(1)->totalVolume() > before * 0.8);
    }
    void closingAWindowDropsItsSnow()
    {
        Simulation sim(14);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1200, 900)});
        sim.setWindows({{1, {200, 300, 600, 400}, true, true}});
        run(sim, 30);
        const int looseBefore = sim.stats().loose;
        sim.removeWindow(1);
        QVERIFY(sim.drift(1) == nullptr);
        QVERIFY(sim.stats().loose > looseBefore);
    }
    void windowOnAnotherDesktopKeepsItsDrift()
    {
        Simulation sim(15);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1200, 900)});
        sim.setWindows({{1, {200, 300, 600, 400}, true, true}});
        run(sim, 30);
        const double v = sim.drift(1)->totalVolume();
        sim.setWindows({});
        run(sim, 1);
        QVERIFY(sim.drift(1) != nullptr);
        QVERIFY(sim.drift(1)->totalVolume() >= v * 0.99);
    }
    // A full drift sheds new snow off its ends: before, the excess dropped from the base of the drift, fell
    // through the window and piled up (multiplied again) on the window below it.
    void fullDriftDoesNotFunnelSnowOntoTheWindowBelow()
    {
        Simulation sim(17);
        Settings s = denseSettings();
        s.accumulation = 5;
        s.maxDriftHeight = 8;
        sim.configure(s);
        sim.setScreens({screen(0, 1600, 900)});
        // B lies lower than A's top edge and inside its width: A's drift shields it from the falling snow.
        sim.setWindows({{1, {100, 200, 1000, 500}, true, true}, {2, {350, 450, 500, 200}, true, true}});
        run(sim, 20); // the flakes spread over the screen at the start have landed; from now on all come from above
        const double start = sim.drift(2) ? sim.drift(2)->totalVolume() : 0.0;
        run(sim, 30);
        QVERIFY(sim.drift(1)->maxHeight() > 7.0);
        const double below = (sim.drift(2) ? sim.drift(2)->totalVolume() : 0.0) - start;
        QVERIFY2(below < sim.drift(1)->totalVolume() * 0.01, qPrintable(QStringLiteral("window below got %1").arg(below)));
    }
    // Shaken-off snow already carries its real volume: landing again must not multiply it by the accumulation.
    void shakenSnowIsNotMultipliedWhenItLandsAgain()
    {
        Simulation sim(18);
        Settings s = denseSettings();
        s.accumulation = 5;
        sim.configure(s);
        sim.setScreens({screen(0, 1600, 900)});
        sim.setWindows({{1, {100, 200, 1000, 500}, true, true}, {2, {350, 450, 500, 200}, true, true}});
        run(sim, 20); // the flakes spread over the screen at the start have landed; from now on all come from above
        const double above = sim.drift(1)->totalVolume();
        QVERIFY(above > 0);
        const double start = sim.drift(2) ? sim.drift(2)->totalVolume() : 0.0;
        sim.shakeAll(); // A's snow comes off as powder and falls onto B
        run(sim, 5);
        const double below = (sim.drift(2) ? sim.drift(2)->totalVolume() : 0.0) - start;
        QVERIFY(below > 0);
        QVERIFY2(below <= above * 1.05, qPrintable(QStringLiteral("shaken %1, landed %2").arg(above).arg(below)));
    }
    void clearAllRemovesEverySnowPile()
    {
        Simulation sim(16);
        sim.configure(denseSettings());
        sim.setScreens({screen(0, 1200, 900)});
        sim.setWindows({{1, {200, 300, 600, 400}, true, true}});
        run(sim, 30);
        sim.clearAll();
        QVERIFY(sim.drift(1)->empty());
        QVERIFY(sim.ground(0)->empty());
        QCOMPARE(sim.stats().loose, 0);
    }
    void collectModes_data()
    {
        QTest::addColumn<int>("mode");
        QTest::addColumn<bool>("active");
        QTest::addColumn<bool>("expected");
        QTest::newRow("all/active") << int(AccumulateMode::AllWindows) << true << true;
        QTest::newRow("all/inactive") << int(AccumulateMode::AllWindows) << false << true;
        QTest::newRow("inactive-only/active") << int(AccumulateMode::InactiveOnly) << true << false;
        QTest::newRow("inactive-only/inactive") << int(AccumulateMode::InactiveOnly) << false << true;
        QTest::newRow("active-only/active") << int(AccumulateMode::ActiveOnly) << true << true;
        QTest::newRow("active-only/inactive") << int(AccumulateMode::ActiveOnly) << false << false;
        QTest::newRow("off/active") << int(AccumulateMode::Off) << true << false;
        QTest::newRow("off/inactive") << int(AccumulateMode::Off) << false << false;
    }
    void collectModes()
    {
        QFETCH(int, mode);
        QFETCH(bool, active);
        QFETCH(bool, expected);
        QCOMPARE(collectsSnow(static_cast<AccumulateMode>(mode), active), expected);
    }
};

QTEST_GUILESS_MAIN(TestSimulation)
#include "test_simulation.moc"
