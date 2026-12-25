// Physics invariants over many randomized (but seeded, so reproducible) desktops: whatever the windows, screens and
// settings do, snow is conserved, drifts stay within their window and below the maximum, covered edges stay clean,
// nothing becomes NaN, and the number of particles stays bounded.
// A failing row names its seed and the first broken invariant with the time it broke; the run is deterministic, so
// the same row fails the same way every time (ctest -R test_physics --output-on-failure).

#include "world.h"

#include <QTest>

using namespace Snowfall;
using namespace SnowfallTest;

namespace
{
ScreenInfo plainScreen(double x, double w, double h)
{
    ScreenInfo s;
    s.geometry = {x, 0, w, h};
    s.groundY = h - 40;
    return s;
}

void run(Simulation &sim, double seconds, double dt = 1.0 / 120.0)
{
    for (double t = 0; t < seconds; t += dt) {
        sim.step(dt);
    }
}

double looseVolume(const Simulation &sim)
{
    double v = 0;
    for (const Flake &f : sim.flakes()) {
        v += f.loose ? f.volume : 0.0f;
    }
    return v;
}

/// x distance from a global x to the nearest visible part of a window's edge.
double distanceToVisible(const std::vector<Segment> &visible, double x)
{
    double best = 1e9;
    for (const Segment &s : visible) {
        if (x >= s.left && x < s.right) {
            return 0;
        }
        best = std::min({best, std::abs(x - s.left), std::abs(x - s.right)});
    }
    return best;
}
} // namespace

class TestPhysics : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void randomScenarios_data()
    {
        QTest::addColumn<unsigned>("seed");
        // 40 desktops in every run; the soak run (ctest -L soak) sets SNOWFALL_PHYSICS_SEEDS to try many more.
        const unsigned seeds = qEnvironmentVariableIsSet("SNOWFALL_PHYSICS_SEEDS") ? qEnvironmentVariableIntValue("SNOWFALL_PHYSICS_SEEDS") : 40;
        for (unsigned seed = 1; seed <= seeds; ++seed) {
            QTest::newRow(qPrintable(QStringLiteral("seed-%1").arg(seed))) << seed;
        }
    }
    // Everything at once: random screens, windows, settings (extremes too), frame rates and a steady stream of
    // events (open, close, jump, drag, shake, resize, raise, switch desktop, shake all, clear, settings, monitors).
    void randomScenarios()
    {
        QFETCH(unsigned, seed);
        World w(seed);
        w.setUp(w.pick(9));
        static const double Rates[] = {1.0 / 30, 1.0 / 60, 1.0 / 144, 1.0 / 240};
        double dt = Rates[w.pick(4)];
        for (int frame = 0; w.time < 30.0 && w.failure.isEmpty(); ++frame) {
            if (frame % 240 == 0 && w.chance(0.3)) {
                dt = Rates[w.pick(4)];
            }
            // Now and then a hitch (compositor stall, suspend): the step is clamped, nothing may break.
            const double step = w.chance(0.002) ? w.uniform(0.1, 3.0) : dt;
            w.frame(step, 2.0);
        }
        QVERIFY2(w.failure.isEmpty(), qPrintable(w.failure));
        const QString rounding = w.checkRounding();
        QVERIFY2(rounding.isEmpty(), qPrintable(rounding));
    }

    void coveredEdgesGetNoSnow_data()
    {
        QTest::addColumn<unsigned>("seed");
        for (unsigned seed = 100; seed < 112; ++seed) {
            QTest::newRow(qPrintable(QStringLiteral("seed-%1").arg(seed))) << seed;
        }
    }
    // Snow lands only on the visible parts of an edge. Settling may let a drift creep a little way under the window
    // that covers it; anything further in fell through the cover.
    void coveredEdgesGetNoSnow()
    {
        QFETCH(unsigned, seed);
        World w(seed);
        w.allowSettingsChanges = false;
        w.setUp(4 + w.pick(6));
        Settings s = w.settings;
        s.accumulateMode = AccumulateMode::AllWindows;
        s.accumulation = 5;
        s.maxDriftHeight = std::min(s.maxDriftHeight, 24.0); // a tall pile slides far sideways, under the cover
        s.density = 150;
        w.settings = s;
        w.sim.configure(s);
        w.push();
        run(w.sim, 15);
        int coveredColumns = 0;
        for (const FakeWindow &win : w.windows) {
            const Drift *d = w.sim.drift(win.id);
            if (!d) {
                continue;
            }
            const auto visible = w.sim.visibleTopEdge(win.id);
            for (size_t i = 0; i < d->columns().size(); ++i) {
                const double x = win.rect.x + (i + 0.5) * Drift::ColumnWidth;
                if (distanceToVisible(visible, x) > 80) {
                    ++coveredColumns;
                    QVERIFY2(d->columns()[i] < 0.01,
                             qPrintable(QStringLiteral("window %1 has %2 px of snow at x=%3 under a cover").arg(win.id).arg(d->columns()[i]).arg(x)));
                }
            }
        }
        Q_UNUSED(coveredColumns); // layouts without covers are fine too: then every column is near a visible part
    }

    void shieldedWindowGetsNothingThroughTheOneAbove_data()
    {
        QTest::addColumn<double>("maxHeight");
        QTest::addColumn<double>("accumulation");
        QTest::addColumn<double>("flakeSize");
        QTest::newRow("full low drift, x5") << 4.0 << 5.0 << 1.0;
        QTest::newRow("full drift, x5, big flakes") << 8.0 << 5.0 << 3.0;
        QTest::newRow("full drift, x5, tiny flakes") << 8.0 << 5.0 << 0.4;
        QTest::newRow("tall drift, x1") << 120.0 << 1.0 << 1.0;
        QTest::newRow("default") << 24.0 << 1.0 << 1.0;
    }
    // Window B lies under A, inside its width, with A's top edge between it and the sky. Whether A's drift is
    // filling or full, no snow may pass through A onto B (1.4.1: a full drift funnelled its excess through).
    void shieldedWindowGetsNothingThroughTheOneAbove()
    {
        QFETCH(double, maxHeight);
        QFETCH(double, accumulation);
        QFETCH(double, flakeSize);
        Simulation sim(42);
        Settings s;
        s.density = 400;
        s.windStrength = 0;
        s.windGustiness = 0;
        s.meltRate = 0;
        s.maxDriftHeight = maxHeight;
        s.accumulation = accumulation;
        s.flakeSize = flakeSize;
        sim.configure(s);
        sim.setScreens({plainScreen(0, 1600, 900)});
        sim.setWindows({{1, {100, 200, 1000, 150}, true, true}, {2, {300, 500, 600, 200}, true, true}});
        run(sim, 20); // the flakes spread over the screen at the start have landed
        const double start = sim.drift(2)->totalVolume();
        const SnowBudget before = sim.budget();
        run(sim, 40);
        const double fellOnA = sim.budget().fallen - before.fallen;
        const double below = sim.drift(2)->totalVolume() - start;
        QVERIFY(fellOnA > 0);
        QVERIFY2(below <= fellOnA * 0.001,
                 qPrintable(QStringLiteral("window below got %1 of %2 that fell").arg(below).arg(fellOnA)));
    }

    void driftComesDownWhole_data()
    {
        QTest::addColumn<double>("flakeSize");
        QTest::addColumn<double>("maxHeight");
        QTest::addColumn<int>("how");
        for (const double size : {0.4, 1.0, 3.0}) {
            for (const double maxH : {24.0, 120.0}) {
                for (int how = 0; how < 3; ++how) {
                    static const char *Hows[] = {"close", "shake all", "shrink"};
                    QTest::newRow(qPrintable(QStringLiteral("size %1, max %2, %3").arg(size).arg(maxH).arg(Hows[how])))
                        << size << maxH << how;
                }
            }
        }
    }
    // Snow that comes off a drift (window closed, shaken, made narrower) flies on as loose powder: all of it, at any
    // flake size and drift height. None of it may vanish on the way (nor be made up).
    void driftComesDownWhole()
    {
        QFETCH(double, flakeSize);
        QFETCH(double, maxHeight);
        QFETCH(int, how);
        Simulation sim(7);
        Settings s;
        s.density = 500; // the heaviest snowfall there is: tall drifts within seconds
        s.fallSpeed = 4;
        s.windStrength = 0;
        s.windGustiness = 0;
        s.meltRate = 0;
        s.accumulation = 5;
        s.flakeSize = flakeSize;
        s.maxDriftHeight = maxHeight;
        sim.configure(s);
        sim.setScreens({plainScreen(0, 1000, 700)});
        const Rect rect{300, 300, 400, 300};
        sim.setWindows({{1, rect, true, true}});
        run(sim, 20);
        // Tall enough for what is tested: near the maximum, or (tiny flakes) columns worth many grains each.
        const double grain = M_PI * 2.6 * 2.6 * flakeSize * flakeSize;
        QVERIFY(sim.drift(1)->maxHeight() > std::min(0.6 * maxHeight, 8 * grain / Drift::ColumnWidth));
        const double onWindow = sim.drift(1)->totalVolume();
        QVERIFY(onWindow > 0);
        const double looseBefore = looseVolume(sim);
        double off = onWindow;
        if (how == 0) {
            sim.removeWindow(1);
        } else if (how == 1) {
            sim.shakeAll();
            off = onWindow - sim.drift(1)->totalVolume();
        } else {
            Rect narrow = rect;
            narrow.w = 100;
            sim.setWindows({{1, narrow, true, true}});
            off = onWindow - sim.drift(1)->totalVolume();
        }
        const double flying = looseVolume(sim) - looseBefore;
        // Small lumps spawn one whole grain with a probability that keeps the amount right on average: allow three
        // standard deviations of that (sqrt(grain x volume)) besides 2 %.
        QVERIFY2(std::abs(flying - off) <= 0.02 * off + 3 * std::sqrt(grain * off),
                 qPrintable(QStringLiteral("%1 px^2 came off, %2 px^2 flies").arg(off).arg(flying)));
    }

    // With the loose pool full, a clump that breaks apart (or a drift that spills) must not lose snow it has no room
    // for: whatever cannot fly is accounted for, and what flies is all there.
    void fullLoosePoolKeepsTheBudget()
    {
        Simulation sim(9);
        Settings s;
        s.density = 500;
        s.fallSpeed = 4;
        s.windStrength = 0;
        s.meltRate = 0;
        s.accumulation = 5;
        s.maxDriftHeight = 120;
        sim.configure(s);
        sim.setScreens({plainScreen(0, 3840, 1200)});
        std::vector<WindowInfo> list;
        for (int i = 0; i < 6; ++i) {
            list.push_back({std::uint64_t(i + 1), {20.0 + i * 630, 200.0 + 40 * i, 600, 300}, true, true});
        }
        sim.setWindows(list);
        run(sim, 20);
        double initial = 0;
        for (const WindowInfo &w : list) {
            initial += sim.drift(w.id)->totalVolume();
        }
        initial += sim.ground(0)->totalVolume() + looseVolume(sim);
        const SnowBudget b0 = sim.budget();
        sim.shakeAll();
        sim.shakeAll();
        QCOMPARE(sim.stats().loose, Simulation::MaxLoose);
        for (int i = 0; i < 120; ++i) {
            sim.step(1.0 / 120.0);
            double now = sim.ground(0)->totalVolume() + looseVolume(sim);
            for (const WindowInfo &w : list) {
                now += sim.drift(w.id)->totalVolume();
            }
            const SnowBudget &b = sim.budget();
            const double expected = initial + (b.fallen - b0.fallen) - (b.melted - b0.melted) - (b.fellOff - b0.fellOff)
                - (b.removed - b0.removed) + (b.rounding - b0.rounding) - (b.dropped - b0.dropped);
            QVERIFY2(std::abs(now - expected) <= 1e-3 * initial + 20,
                     qPrintable(QStringLiteral("frame %1: %2 present, %3 expected").arg(i).arg(now).arg(expected)));
        }
    }

    // A window resized in sub-pixel steps (fractional scaling, smooth resize) keeps a drift as wide as itself.
    void subPixelResizeKeepsTheDriftWithinTheWindow()
    {
        Simulation sim(5);
        Settings s;
        s.density = 300;
        s.windStrength = 0;
        s.meltRate = 0;
        sim.configure(s);
        sim.setScreens({plainScreen(0, 1600, 900)});
        Rect r{300, 300, 600, 300};
        sim.setWindows({{1, r, true, true}});
        run(sim, 10);
        for (int i = 0; i < 1000; ++i) { // 600 -> 300 px in 0.3 px steps
            r.w -= 0.3;
            sim.setWindows({{1, r, true, true}});
            sim.step(1.0 / 120.0);
            QVERIFY2(std::abs(sim.drift(1)->width() - r.w) <= 0.5,
                     qPrintable(QStringLiteral("drift %1 px on a %2 px window").arg(sim.drift(1)->width()).arg(r.w)));
        }
        for (int i = 0; i < 1000; ++i) { // and back
            r.w += 0.3;
            sim.setWindows({{1, r, true, true}});
            sim.step(1.0 / 120.0);
            QVERIFY2(std::abs(sim.drift(1)->width() - r.w) <= 0.5,
                     qPrintable(QStringLiteral("drift %1 px on a %2 px window").arg(sim.drift(1)->width()).arg(r.w)));
        }
    }

    // The same seed gives the same world: every scenario above can be replayed exactly.
    void sameSeedSameWorld()
    {
        auto runOnce = [](unsigned seed) {
            World w(seed);
            w.setUp(5);
            while (w.time < 10) {
                w.frame(1.0 / 60.0, 2.0);
            }
            return w.totalSnow();
        };
        QCOMPARE(runOnce(3), runOnce(3));
    }
};

QTEST_GUILESS_MAIN(TestPhysics)
#include "test_physics.moc"
