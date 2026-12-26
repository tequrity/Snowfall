#include "look.h"
#include "simulation.h"

#include <QTest>

#include <algorithm>
#include <cmath>
#include <set>

using namespace Snowfall;

namespace
{
Flake flake(double x, float phase, float rate = 0.5f, std::uint8_t tint = 0)
{
    Flake f;
    f.x = x;
    f.r = 2;
    f.alpha = 0.8f;
    f.pulsePhase = phase;
    f.pulseRate = rate;
    f.tint = tint;
    return f;
}

Settings pulsing(PulseSync sync)
{
    Settings s;
    s.pulseDepth = 1;
    s.pulseSpeed = 0.3;
    s.pulseSync = sync;
    return s;
}
} // namespace

class TestLook : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void defaultsLookLikePlainSnow()
    {
        const Settings s;
        const Flake f = flake(100, 0.3f);
        for (double t : {0.0, 1.3, 7.7}) {
            const Look::FlakeLook l = Look::lookOf(f, t, s);
            QCOMPARE(l.color, (Look::Rgb{1, 1, 1}));
            QCOMPARE(l.alpha, f.alpha);
            QCOMPARE(l.haloAlpha, 0.0f);
        }
        const Look::DriftLook d = Look::driftLook(s, 3);
        QCOMPARE(d.tint, (Look::Rgb{1, 1, 1}));
        QCOMPARE(d.emission, 0.0f);
    }
    void fullSpeedMeansSteadyLight()
    {
        Settings s = pulsing(PulseSync::Random);
        s.pulseSpeed = 1;
        QCOMPARE(Look::pulsePeriod(1.0), 0.0);
        for (double t = 0; t < 10; t += 0.37) {
            QCOMPARE(Look::pulse(s, 0.4, 0.2, 50, t), 1.0);
        }
    }
    void noDepthMeansSteadyLight()
    {
        Settings s = pulsing(PulseSync::Random);
        s.pulseDepth = 0;
        for (double t = 0; t < 10; t += 0.37) {
            QCOMPARE(Look::pulse(s, 0.4, 0.2, 50, t), 1.0);
        }
    }
    void slowerSpeedMeansLongerPeriod()
    {
        QCOMPARE(Look::pulsePeriod(0.0), Look::SlowestPeriod);
        double previous = 1e9;
        for (double v = 0; v < 0.99; v += 0.05) {
            const double p = Look::pulsePeriod(v);
            QVERIFY(p < previous && p >= Look::FastestPeriod);
            previous = p;
        }
    }
    void togetherPulsesAllFlakesAtOnce()
    {
        const Settings s = pulsing(PulseSync::Together);
        for (double t = 0; t < 8; t += 0.5) {
            const double a = Look::pulse(s, 0.1, 0.9, 0, t), b = Look::pulse(s, 0.7, 0.2, 900, t);
            QCOMPARE(a, b);
        }
        // ...and it really swings from dark to full.
        double lo = 1, hi = 0;
        for (double t = 0; t < 8; t += 0.05) {
            const double v = Look::pulse(s, 0, 0, 0, t);
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
        QVERIFY(lo < 0.05 && hi > 0.95);
    }
    void randomPulsesEachFlakeOnItsOwn()
    {
        const Settings s = pulsing(PulseSync::Random);
        std::set<int> levels;
        for (int i = 0; i < 20; ++i) {
            levels.insert(int(Look::pulse(s, i / 20.0, (i * 7 % 20) / 20.0, 0, 2.0) * 100));
        }
        QVERIFY2(levels.size() > 10, "flakes at the same moment should be at different brightness");
    }
    void wavePhaseFollowsX()
    {
        const Settings s = pulsing(PulseSync::Wave);
        // Same x: same brightness whatever the flake; different x: different brightness.
        QCOMPARE(Look::pulse(s, 0.1, 0.1, 300, 1.0), Look::pulse(s, 0.8, 0.9, 300, 1.0));
        QVERIFY(std::abs(Look::pulse(s, 0, 0, 0, 1.0) - Look::pulse(s, 0, 0, 350, 1.0)) > 0.1);
    }
    void multicolorUsesOnlyPaletteColors()
    {
        Settings s;
        s.colorMode = ColorMode::Multicolor;
        std::set<unsigned> seen;
        for (int t = 0; t < 40; ++t) {
            const Look::Rgb c = Look::lookOf(flake(0, 0, 0.5f, std::uint8_t(t)), 0, s).color;
            const unsigned packed = (unsigned(std::lround(c.r * 255)) << 16) | (unsigned(std::lround(c.g * 255)) << 8)
                | unsigned(std::lround(c.b * 255));
            QVERIFY(std::find(Look::Palette.begin(), Look::Palette.end(), packed) != Look::Palette.end());
            seen.insert(packed);
        }
        QCOMPARE(seen.size(), Look::Palette.size());
        // Drifts of a garland stay white.
        QCOMPARE(Look::driftLook(s, 0).tint, (Look::Rgb{1, 1, 1}));
    }
    void singleColorTintsFlakesAndDrifts()
    {
        Settings s;
        s.flakeColor = 0xFF8CC6;
        const Look::Rgb pink = Look::rgb(0xFF8CC6);
        QCOMPARE(Look::lookOf(flake(0, 0), 0, s).color, pink);
        QCOMPARE(Look::driftLook(s, 0).tint, pink);
    }
    void glowAddsAHaloWithinTheLimit()
    {
        Settings s;
        s.glow = 1;
        const Flake f = flake(0, 0);
        const Look::FlakeLook l = Look::lookOf(f, 0, s);
        QVERIFY(l.haloAlpha > 0);
        QVERIFY(l.haloRadius > f.r * 2 && l.haloRadius <= f.r * Look::MaxHaloRadii + 1e-4);
        QVERIFY(Look::driftLook(s, 0).emission > 0);
    }
    void extraBrightnessGlowsEvenWithoutGlow()
    {
        Settings s;
        s.brightness = 2;
        const Look::FlakeLook l = Look::lookOf(flake(0, 0), 0, s);
        QCOMPARE(l.alpha, 0.8f); // the sprite cannot get more opaque...
        QVERIFY(l.haloAlpha > 0); // ...so the extra light shines around it
    }
    void dimPulseDimsTheFlakeAndItsHalo()
    {
        Settings s = pulsing(PulseSync::Together);
        s.glow = 1;
        const double period = Look::pulsePeriod(s.pulseSpeed);
        const double darkest = period * 0.75; // sin = -1
        const Look::FlakeLook l = Look::lookOf(flake(0, 0), darkest, s);
        QVERIFY(l.alpha < 0.02f);
        QVERIFY(l.haloAlpha < 0.02f);
    }
    void stylesRoundTripAndKeepOtherSettings()
    {
        for (Look::Style style : {Look::Style::Snow, Look::Style::Fireflies, Look::Style::Garland}) {
            Settings s;
            s.density = 222;
            s.flakeSize = 2;
            Look::applyStyle(s, style);
            QCOMPARE(Look::styleOf(s), style);
            QCOMPARE(s.density, 222.0);
            QCOMPARE(s.flakeSize, 2.0);
            Settings sane = s;
            sane.sanitize();
            QCOMPARE(sane, s); // presets lie within the valid ranges
        }
        QCOMPARE(Look::styleOf(Settings()), Look::Style::Snow);
    }
    void firefliesFlyAndGlow()
    {
        Settings s;
        Look::applyStyle(s, Look::Style::Fireflies);
        QCOMPARE(s.motion, Motion::Hover);
        QVERIFY(s.glow > 0 && s.pulseDepth > 0);
    }
    void anyManualChangeIsCustom()
    {
        Settings s;
        Look::applyStyle(s, Look::Style::Fireflies);
        s.glow = 0.2;
        QCOMPARE(Look::styleOf(s), Look::Style::Custom);
        Look::applyStyle(s, Look::Style::Garland);
        s.flakeColor = 0x123456; // a garland's colours come from the palette: the single colour does not matter
        QCOMPARE(Look::styleOf(s), Look::Style::Garland);
        s.motion = Motion::Hover;
        QCOMPARE(Look::styleOf(s), Look::Style::Custom);
    }
};

QTEST_GUILESS_MAIN(TestLook)
#include "test_look.moc"
