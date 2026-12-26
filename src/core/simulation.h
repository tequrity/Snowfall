// The whole snow world: falling flakes, wind, drifts on windows and on the ground.
// Pure logic (no KWin, no OpenGL) so it can be unit-tested and reused.
#pragma once

#include "drift.h"
#include "settings.h"
#include "shake.h"
#include "wind.h"

#include <cstdint>
#include <random>
#include <unordered_map>
#include <vector>

namespace Snowfall
{

struct Rect {
    double x = 0, y = 0, w = 0, h = 0;
    double right() const
    {
        return x + w;
    }
    double bottom() const
    {
        return y + h;
    }
    bool containsX(double px) const
    {
        return px >= x && px < right();
    }
    bool operator==(const Rect &) const = default;
};

struct ScreenInfo {
    Rect geometry;
    double groundY = 0; // y of the surface snow lies on (top of the panel / bottom of the work area)
    // Horizontal extent of that surface (a floating panel is narrower than the screen). Equal = whole screen.
    double groundLeft = 0, groundRight = 0;
    bool hidden = false; // e.g. covered by a fullscreen window: no snow is drawn or simulated there
};

/// A window as seen by the simulation, in stacking order bottom -> top.
struct WindowInfo {
    std::uint64_t id = 0;
    Rect rect;
    bool collects = false; // snow may land on its top edge (depends on mode, window type)
    bool occludes = true;  // hides edges of windows below it
};

struct Flake {
    double x = 0, y = 0;
    double vx = 0, vy = 0; // vx is only used by loose flakes (shaken off / spilled)
    double r = 1;
    double terminalVy = 60;
    float swayAmp = 0, swayFreq = 1, phase = 0;
    float alpha = 1;
    float volume = 0; // snow volume this flake carries (px^2)
    std::uint8_t layer = 0;
    bool loose = false;
    float breakIn = 0; // a shaken-off clump breaks into powder after this many seconds (0 = not a clump)
    int home = 0; // screen index it respawns on
    // Loose snow shaken off a window falls down in front of it and never lands back on that window (0 = none).
    std::uint64_t from = 0;
    // Look (see look.h): colour index for Multicolor, pulse phase and tempo, all 0..1 except tint.
    std::uint8_t tint = 0;
    float pulsePhase = 0, pulseRate = 0.5f;
};

/// A horizontal interval of a window's top edge that is not covered by windows above.
struct Segment {
    double left, right;
};

struct Stats {
    int flakes = 0;
    int loose = 0;
    int drifts = 0;
    double driftVolume = 0;
    double maxDriftHeight = 0;
    double groundVolume = 0;
};

/// Where snow came from and where it went since the simulation was created (px^2). Diagnostics and tests: together
/// with the snow lying in drifts and carried by loose grains it must balance, so snow cannot appear from nowhere.
struct SnowBudget {
    double fallen = 0;   // fresh snow that landed (flake volume x accumulation): the only source
    double melted = 0;   // melted away
    double fellOff = 0;  // loose snow that fell past the bottom of the screens
    double removed = 0;  // cleared on purpose: clear all, maximized window, ground off / cut / over its maximum,
                         // shaken-off grains landing while accumulation is 0, crumbs of forgotten windows
    double spilled = 0;  // came off a drift as loose powder (a transfer, not a source or sink)
    double rounding = 0; // volume of the powder grains spawned minus the spilled volume (grains are whole)
    double dropped = 0;  // spilled snow for which there was no room in the loose pool

    /// Snow there should be now, given the amount there was at the start.
    double expected(double initial = 0) const
    {
        return initial + fallen - melted - fellOff - removed + rounding - dropped;
    }
};

class Simulation
{
public:
    /// A window top closer than this to the top of its screen collects no snow (px).
    static constexpr double MinRoomAbove = 8.0;
    /// At most this many loose grains (snow that came off drifts) fly at once.
    static constexpr int MaxLoose = 4000;

    explicit Simulation(unsigned seed = std::random_device{}());

    void configure(const Settings &settings);
    const Settings &settings() const
    {
        return m_settings;
    }

    void setScreens(const std::vector<ScreenInfo> &screens);
    const std::vector<ScreenInfo> &screens() const
    {
        return m_screens;
    }
    /// Windows currently visible on screen, bottom -> top. Windows missing from the list keep their drift.
    void setWindows(const std::vector<WindowInfo> &windows);
    /// A window was closed: its snow falls down.
    void removeWindow(std::uint64_t id);

    void step(double dt);

    void shakeAll();
    void clearAll();

    const std::vector<Flake> &flakes() const
    {
        return m_flakes;
    }
    const Drift *drift(std::uint64_t windowId) const;
    const Drift *ground(int screenIndex) const;
    /// Visible (uncovered) parts of a window's top edge, in global x. Empty if none / unknown window.
    std::vector<Segment> visibleTopEdge(std::uint64_t windowId) const;

    double wind() const
    {
        return m_wind.value();
    }
    Stats stats() const;
    const SnowBudget &budget() const
    {
        return m_budget;
    }

private:
    struct WindowState {
        Rect rect;
        Drift drift;
        ShakeDetector shake;
        bool seen = false; // present in the latest setWindows()
        bool collects = false;
        std::vector<Segment> visible;
    };

    void rebuildPool();
    Flake makeFlake(int screen, bool anywhere);
    void respawn(Flake &f);
    bool spawnLoose(double gx, double gy, double volume, double vx, double vy, std::uint64_t from = 0);
    void spill(const std::vector<Spill> &spills, double originX, double originY, double vx, double vy,
               std::uint64_t from = 0);
    void computeVisibility();
    double bottomAt(double x, int home) const;
    bool roomAbove(const Rect &r) const;
    bool tryLand(Flake &f, double prevBottom);
    void hover(Flake &f, double dt, double wind);
    void account(const Flake &f, double gain);
    void meltDrift(Drift &d, double dt, double rate);

    Settings m_settings;
    Wind m_wind;
    std::mt19937 m_rng;
    std::mt19937 m_lookRng; // separate stream: the look never changes where flakes fall
    std::vector<ScreenInfo> m_screens;
    std::vector<Drift> m_ground;
    std::vector<Flake> m_flakes;
    std::vector<std::uint64_t> m_order; // stacking order of seen windows, bottom -> top
    std::unordered_map<std::uint64_t, WindowState> m_windows;
    double m_time = 0;
    double m_unionLeft = 0, m_unionRight = 0;
    int m_poolSize = 0;
    int m_looseCount = 0;
    SnowBudget m_budget;
};

} // namespace Snowfall
