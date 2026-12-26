// Randomized but seeded desktop scenarios for the physics tests: screens, windows that open, move, get dragged,
// shaken, resized and closed, settings that change (extremes included), and checks of the invariants that must
// hold after every frame. Shared by test_physics (many short scenarios) and test_soak (one very long one).
#pragma once

#include "simulation.h"

#include <QString>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <random>
#include <set>
#include <vector>

namespace SnowfallTest
{

using namespace Snowfall;

/// One window of the fake desktop, as an engine would track it.
struct FakeWindow {
    std::uint64_t id = 0;
    Rect rect;
    bool normal = true;    // false: a tooltip / notification (collects nothing, hides nothing)
    bool onDesktop = true; // false: on another virtual desktop (missing from setWindows, keeps its drift)
    // Scripted motion, if any.
    enum class Motion { None, Shake, Drag, Shrink } motion = Motion::None;
    double motionLeft = 0, motionTime = 0, originX = 0, velocity = 0;
};

class World
{
public:
    explicit World(unsigned seed)
        : sim(seed)
        , rng(seed * 2654435761u + 12345u)
    {
    }

    Simulation sim;
    std::mt19937 rng;
    Settings settings;
    std::vector<ScreenInfo> screens;
    std::vector<FakeWindow> windows; // bottom -> top
    std::set<std::uint64_t> everSeen;
    std::uint64_t nextId = 1;
    double initialSnow = 0;
    double time = 0;
    QString failure; // first broken invariant, empty while all hold
    // Event switches (the soak test keeps the world realistic, the property test throws everything at it).
    bool allowClearAll = true;
    bool allowScreenChanges = true;
    bool allowSettingsChanges = true;

    double uniform(double a, double b)
    {
        return std::uniform_real_distribution<double>(a, b)(rng);
    }
    int pick(int n)
    {
        return std::uniform_int_distribution<int>(0, n - 1)(rng);
    }
    bool chance(double p)
    {
        return uniform(0, 1) < p;
    }

    // ---- set-up -----------------------------------------------------------------------------------------------

    /// A value at the low end, the high end, the default, or anywhere in between.
    double extreme(double lo, double hi, double def)
    {
        switch (pick(5)) {
        case 0:
            return lo;
        case 1:
            return hi;
        case 2:
            return def;
        default:
            return uniform(lo, hi);
        }
    }

    Settings randomSettings()
    {
        Settings s;
        s.density = extreme(10, 300, 110); // 500 is allowed too; 300 keeps hundreds of scenarios fast
        s.flakeSize = extreme(0.4, 3.0, 1.0);
        s.fallSpeed = extreme(0.2, 4.0, 1.0);
        s.windStrength = extreme(0, 200, 25);
        s.windGustiness = extreme(0, 1, 0.5);
        s.windDirection = extreme(-1, 1, 0);
        s.accumulateMode = static_cast<AccumulateMode>(pick(4));
        s.accumulation = extreme(0, 5, 1);
        s.maxDriftHeight = extreme(2, 120, 24);
        s.groundEnabled = !chance(0.2);
        s.maxGroundHeight = extreme(2, 120, 18);
        s.meltRate = extreme(0, 60, 2);
        s.shakeSensitivity = extreme(0, 1, 0.5);
        s.motion = chance(0.2) ? Snowfall::Motion::Hover : Snowfall::Motion::Fall; // fireflies
        s.sanitize();
        return s;
    }

    std::vector<ScreenInfo> randomScreens()
    {
        static const double Sizes[][2] = {{1920, 1080}, {2560, 1440}, {1280, 800}, {1080, 1920}, {800, 600}, {3840, 1080}};
        const int count = 1 + pick(3);
        std::vector<ScreenInfo> out;
        double x = 0;
        for (int i = 0; i < count; ++i) {
            const auto &sz = Sizes[pick(6)];
            ScreenInfo s;
            // Side by side, tops not always aligned (different heights / offsets).
            s.geometry = {x, chance(0.3) ? uniform(0, 200) : 0.0, sz[0], sz[1]};
            const double panel = chance(0.2) ? 0.0 : uniform(24, 60);
            s.groundY = s.geometry.bottom() - panel;
            if (chance(0.3)) { // floating panel, narrower than the screen
                s.groundLeft = s.geometry.x + uniform(0, sz[0] / 3);
                s.groundRight = s.geometry.right() - uniform(0, sz[0] / 3);
            }
            s.hidden = chance(0.1);
            out.push_back(s);
            x += sz[0];
        }
        return out;
    }

    Rect randomRect()
    {
        const ScreenInfo &s = screens[pick(static_cast<int>(screens.size()))];
        const Rect &g = s.geometry;
        if (chance(0.1)) { // maximized: no room above for snow
            return {g.x, g.y, g.w, g.h - 40};
        }
        const double w = uniform(80, std::max(120.0, g.w * 0.8));
        const double h = uniform(60, std::max(100.0, g.h * 0.7));
        // Sometimes a fractional geometry (fractional scaling), sometimes reaching past the screen edge.
        double x = g.x + uniform(-0.1 * w, g.w - 0.9 * w);
        double y = g.y + uniform(0, g.h * 0.8);
        if (chance(0.5)) {
            x = std::round(x);
            y = std::round(y);
        }
        return {x, y, std::round(w * 4) / 4, std::round(h)};
    }

    void openWindow()
    {
        FakeWindow w;
        w.id = nextId++;
        w.rect = randomRect();
        w.normal = !chance(0.1);
        windows.push_back(w);
    }

    void setUp(int windowCount)
    {
        settings = randomSettings();
        sim.configure(settings);
        screens = randomScreens();
        sim.setScreens(screens);
        for (int i = 0; i < windowCount; ++i) {
            openWindow();
        }
        push();
        initialSnow = totalSnow();
    }

    // ---- what the engine would send ---------------------------------------------------------------------------

    void push()
    {
        sim.setWindows(windowList());
    }

    std::vector<WindowInfo> windowList()
    {
        std::vector<WindowInfo> list;
        // The active window is the topmost normal one on this desktop.
        std::uint64_t active = 0;
        for (const FakeWindow &w : windows) {
            if (w.onDesktop && w.normal) {
                active = w.id;
            }
        }
        for (const FakeWindow &w : windows) {
            if (!w.onDesktop) {
                continue;
            }
            WindowInfo info;
            info.id = w.id;
            info.rect = w.rect;
            info.collects = w.normal && collectsSnow(settings.accumulateMode, w.id == active);
            info.occludes = w.normal;
            list.push_back(info);
            everSeen.insert(w.id);
        }
        return list;
    }

    void close(size_t index)
    {
        const std::uint64_t id = windows[index].id;
        windows.erase(windows.begin() + static_cast<long>(index));
        sim.removeWindow(id);
        push();
    }

    // ---- random events ----------------------------------------------------------------------------------------

    void randomEvent()
    {
        const double r = uniform(0, 1);
        if (windows.empty() || r < 0.08) {
            if (windows.size() < 12) {
                openWindow();
                push();
            }
            return;
        }
        const size_t i = static_cast<size_t>(pick(static_cast<int>(windows.size())));
        FakeWindow &w = windows[i];
        if (r < 0.18) {
            close(i);
        } else if (r < 0.30) { // jump somewhere else (moved by a shortcut, another screen)
            w.rect = randomRect();
            push();
        } else if (r < 0.42) { // brisk drag
            w.motion = FakeWindow::Motion::Drag;
            w.motionLeft = uniform(0.3, 1.5);
            w.velocity = uniform(-900, 900);
        } else if (r < 0.52) { // shake it
            w.motion = FakeWindow::Motion::Shake;
            w.motionLeft = uniform(0.3, 1.2);
            w.motionTime = 0;
            w.originX = w.rect.x;
        } else if (r < 0.60) { // resize, sometimes in sub-pixel steps (fractional scaling)
            if (chance(0.5)) {
                w.motion = FakeWindow::Motion::Shrink;
                w.motionLeft = uniform(0.5, 2.0);
                w.velocity = uniform(-60, 60); // px/s of width
            } else {
                w.rect.w = std::max(40.0, w.rect.w * uniform(0.3, 1.8));
                push();
            }
        } else if (r < 0.70) { // raise to the top
            FakeWindow copy = w;
            windows.erase(windows.begin() + static_cast<long>(i));
            windows.push_back(copy);
            push();
        } else if (r < 0.76) { // switch desktop for it / bring it back
            w.onDesktop = !w.onDesktop;
            push();
        } else if (r < 0.80) {
            sim.shakeAll();
        } else if (r < 0.82 && allowClearAll) {
            sim.clearAll();
        } else if (r < 0.88 && allowSettingsChanges) {
            settings = randomSettings();
            sim.configure(settings);
            push(); // the accumulate mode decides which windows collect
        } else if (r < 0.92 && allowScreenChanges) {
            if (chance(0.5)) {
                screens = randomScreens(); // monitor plugged / unplugged
            } else {
                ScreenInfo &s = screens[static_cast<size_t>(pick(static_cast<int>(screens.size())))];
                if (chance(0.5)) {
                    s.hidden = !s.hidden; // fullscreen window on it
                } else { // panel floats / unfloats
                    s.groundY = s.geometry.bottom() - uniform(0, 60);
                    s.groundLeft = s.geometry.x + uniform(0, 100);
                    s.groundRight = s.geometry.right() - uniform(0, 100);
                }
            }
            sim.setScreens(screens);
            push();
        }
    }

    void animate(double dt)
    {
        bool changed = false;
        for (FakeWindow &w : windows) {
            if (w.motion == FakeWindow::Motion::None) {
                continue;
            }
            w.motionLeft -= dt;
            w.motionTime += dt;
            switch (w.motion) {
            case FakeWindow::Motion::Shake:
                w.rect.x = w.originX + 80 * std::sin(2 * M_PI * 5 * w.motionTime);
                break;
            case FakeWindow::Motion::Drag:
                w.rect.x += w.velocity * dt;
                break;
            case FakeWindow::Motion::Shrink:
                w.rect.w = std::max(40.0, w.rect.w + w.velocity * dt);
                break;
            case FakeWindow::Motion::None:
                break;
            }
            if (w.motionLeft <= 0) {
                w.motion = FakeWindow::Motion::None;
            }
            changed = changed || w.onDesktop;
        }
        if (changed) {
            push();
        }
    }

    /// One frame: scripted motion, maybe a random event, the simulation step, then every invariant.
    void frame(double dt, double eventRate)
    {
        animate(dt);
        if (chance(eventRate * dt)) {
            randomEvent();
        }
        sim.step(dt);
        time += dt;
        if (failure.isEmpty()) {
            check();
        }
    }

    // ---- invariants -------------------------------------------------------------------------------------------

    double totalSnow() const
    {
        double v = 0;
        for (const std::uint64_t id : everSeen) {
            if (const Drift *d = sim.drift(id)) {
                v += d->totalVolume();
            }
        }
        for (int s = 0; s < static_cast<int>(screens.size()); ++s) {
            if (const Drift *g = sim.ground(s)) {
                v += g->totalVolume();
            }
        }
        for (const Flake &f : sim.flakes()) {
            if (f.loose) {
                v += f.volume;
            }
        }
        return v;
    }

    int expectedPool() const
    {
        int n = 0;
        for (const ScreenInfo &s : screens) {
            n += static_cast<int>(s.geometry.w * s.geometry.h / 1e6 * sim.settings().density);
        }
        return n;
    }

    void fail(const QString &what)
    {
        if (failure.isEmpty()) {
            failure = QStringLiteral("t=%1 s: %2").arg(time, 0, 'f', 3).arg(what);
        }
    }

    static bool finite(double v)
    {
        return std::isfinite(v);
    }

    void checkDrift(const Drift &d, double maxH, const QString &name)
    {
        for (const float h : d.columns()) {
            if (!finite(h) || h < 0) {
                return fail(name + QStringLiteral(": bad height %1").arg(h));
            }
        }
        if (d.maxHeight() > maxH + 1e-3) {
            fail(name + QStringLiteral(": height %1 over the maximum %2").arg(d.maxHeight()).arg(maxH));
        }
        const size_t columns = static_cast<size_t>(std::max(1.0, std::ceil(d.width() / Drift::ColumnWidth)));
        if (d.columns().size() != columns) {
            fail(name + QStringLiteral(": %1 columns for width %2").arg(d.columns().size()).arg(d.width()));
        }
    }

    void check()
    {
        const Settings &s = sim.settings();
        // Flakes: finite, sane, counted.
        int loose = 0, regular = 0;
        for (const Flake &f : sim.flakes()) {
            if (!finite(f.x) || !finite(f.y) || !finite(f.vx) || !finite(f.vy) || !finite(f.r) || !finite(f.volume)) {
                return fail(QStringLiteral("flake with NaN/inf"));
            }
            if (f.r <= 0 || f.volume < 0 || f.alpha < 0 || f.alpha > 1) {
                return fail(QStringLiteral("flake r=%1 volume=%2 alpha=%3").arg(f.r).arg(f.volume).arg(f.alpha));
            }
            (f.loose ? loose : regular)++;
            // Fireflies stay in the air of a screen: never above it, never down on the ground.
            if (!f.loose && s.motion == Snowfall::Motion::Hover && f.home >= 0 && f.home < static_cast<int>(screens.size())) {
                const ScreenInfo &sc = sim.screens()[f.home];
                if (f.y < sc.geometry.y || f.y > std::max(sc.geometry.y + 12.0, sc.groundY)) {
                    return fail(QStringLiteral("firefly at y=%1 outside screen %2 (%3..%4)").arg(f.y).arg(f.home).arg(sc.geometry.y).arg(sc.groundY));
                }
            }
        }
        if (regular != expectedPool()) {
            fail(QStringLiteral("%1 falling flakes, expected %2").arg(regular).arg(expectedPool()));
        }
        if (loose > Simulation::MaxLoose) {
            fail(QStringLiteral("%1 loose grains, cap %2").arg(loose).arg(Simulation::MaxLoose));
        }
        if (!finite(sim.wind())) {
            fail(QStringLiteral("wind is NaN/inf"));
        }
        // Drifts: within their window, never over the maximum.
        for (const FakeWindow &w : windows) {
            const Drift *d = sim.drift(w.id);
            if (!d) {
                continue;
            }
            const QString name = QStringLiteral("window %1").arg(w.id);
            checkDrift(*d, s.maxDriftHeight, name);
            if (w.onDesktop && std::abs(d->width() - w.rect.w) > 0.5) {
                fail(name + QStringLiteral(": drift %1 px wide on a %2 px window").arg(d->width()).arg(w.rect.w));
            }
        }
        for (int i = 0; i < static_cast<int>(screens.size()); ++i) {
            const Drift *g = sim.ground(i);
            if (!g) {
                fail(QStringLiteral("no ground for screen %1").arg(i));
                continue;
            }
            checkDrift(*g, s.maxGroundHeight, QStringLiteral("ground %1").arg(i));
            if (!s.groundEnabled && !g->empty()) {
                fail(QStringLiteral("ground %1 has snow while disabled").arg(i));
            }
        }
        // Snow is conserved: what lies and flies now = what fell - melted - fell off - cleared (+ grain rounding).
        const SnowBudget &b = sim.budget();
        const double now = totalSnow();
        const double expected = b.expected(initialSnow);
        const double scale = initialSnow + b.fallen + b.spilled;
        if (std::abs(now - expected) > 2e-3 * scale + 20.0) {
            fail(QStringLiteral("snow not conserved: %1 px^2 present, %2 expected (fallen %3, melted %4, fell off %5, "
                                "removed %6, spilled %7, rounding %8, dropped %9)")
                     .arg(now)
                     .arg(expected)
                     .arg(b.fallen)
                     .arg(b.melted)
                     .arg(b.fellOff)
                     .arg(b.removed)
                     .arg(b.spilled)
                     .arg(b.rounding)
                     .arg(b.dropped));
        }
    }

    /// Powder grains are whole: the spawned volume follows the spilled one on average, it is never systematically
    /// smaller (snow lost) or larger (snow made up).
    QString checkRounding() const
    {
        const SnowBudget &b = sim.budget();
        const double unit = M_PI * 2.6 * 2.6 * 9.0; // largest grain (flake size 3)
        if (std::abs(b.rounding) > 0.05 * b.spilled + 30 * unit) {
            return QStringLiteral("grain rounding %1 of %2 spilled").arg(b.rounding).arg(b.spilled);
        }
        return {};
    }
};

} // namespace SnowfallTest
