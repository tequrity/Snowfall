#include "simulation.h"

#include "look.h"

#include <algorithm>
#include <cmath>

namespace Snowfall
{

namespace
{
struct Layer {
    double share, rmin, rmax, speed, alpha;
};
// Far (small, slow, faint) -> near (big, fast, bright). Same look as the original prototype.
constexpr Layer Layers[3] = {
    {0.55, 0.8, 1.6, 35, 0.55},
    {0.32, 1.6, 2.8, 65, 0.80},
    {0.13, 2.8, 4.6, 110, 0.95},
};
constexpr double Gravity = 900.0;  // px/s^2 for loose snow
constexpr double EdgeMargin = 40.0; // flakes spawn / wrap slightly outside the screens
constexpr double HoverMargin = 12.0; // fireflies keep this far from the top of the screen and from the ground
} // namespace

Simulation::Simulation(unsigned seed)
    : m_wind(seed ^ 0x9e3779b9u)
    , m_rng(seed)
    , m_lookRng(seed ^ 0x51f15eedu)
{
    configure(m_settings);
}

void Simulation::configure(const Settings &settings)
{
    const bool poolChanged = settings.density != m_settings.density || settings.flakeSize != m_settings.flakeSize
        || settings.fallSpeed != m_settings.fallSpeed || settings.motion != m_settings.motion || m_flakes.empty();
    m_settings = settings;
    m_settings.sanitize();
    m_wind.configure(m_settings.windStrength, m_settings.windGustiness, m_settings.windDirection);
    if (!m_settings.groundEnabled) {
        for (Drift &g : m_ground) {
            m_budget.removed += g.totalVolume();
            g.clear();
        }
    }
    if (poolChanged) {
        rebuildPool();
    }
}

namespace
{
double groundLeftOf(const ScreenInfo &s)
{
    return s.groundRight > s.groundLeft ? s.groundLeft : s.geometry.x;
}
double groundWidthOf(const ScreenInfo &s)
{
    return s.groundRight > s.groundLeft ? s.groundRight - s.groundLeft : s.geometry.w;
}
} // namespace

void Simulation::setScreens(const std::vector<ScreenInfo> &screens)
{
    bool geometryChanged = screens.size() != m_screens.size();
    for (size_t i = 0; !geometryChanged && i < screens.size(); ++i) {
        geometryChanged = !(screens[i].geometry == m_screens[i].geometry);
    }
    // The ground surface may move (panel floats / unfloats) without the screens changing.
    for (size_t i = screens.size(); i < m_ground.size(); ++i) {
        m_budget.removed += m_ground[i].totalVolume();
    }
    m_ground.resize(screens.size());
    for (size_t i = 0; i < screens.size(); ++i) {
        const bool moved = i >= m_screens.size() || groundLeftOf(screens[i]) != groundLeftOf(m_screens[i])
            || groundWidthOf(screens[i]) != groundWidthOf(m_screens[i]);
        if (moved) {
            // Ground snow that no longer fits is gone (it does not fall off the screen edge).
            const double before = m_ground[i].totalVolume();
            m_ground[i].resize(groundWidthOf(screens[i]));
            m_budget.removed += before - m_ground[i].totalVolume();
        }
    }
    m_screens = screens;
    if (!geometryChanged) {
        return;
    }
    if (!m_screens.empty()) {
        m_unionLeft = m_screens.front().geometry.x;
        m_unionRight = m_screens.front().geometry.right();
        for (const ScreenInfo &s : m_screens) {
            m_unionLeft = std::min(m_unionLeft, s.geometry.x);
            m_unionRight = std::max(m_unionRight, s.geometry.right());
        }
    }
    rebuildPool();
}

void Simulation::rebuildPool()
{
    // Keep loose snow (it belongs to drifts), rebuild the regular pool.
    std::vector<Flake> loose;
    for (const Flake &f : m_flakes) {
        if (f.loose) {
            loose.push_back(f);
        }
    }
    m_flakes.clear();
    for (int s = 0; s < static_cast<int>(m_screens.size()); ++s) {
        const Rect &g = m_screens[s].geometry;
        const int count = static_cast<int>(g.w * g.h / 1e6 * m_settings.density);
        for (int i = 0; i < count; ++i) {
            m_flakes.push_back(makeFlake(s, true));
        }
    }
    m_poolSize = static_cast<int>(m_flakes.size());
    m_flakes.insert(m_flakes.end(), loose.begin(), loose.end());
}

Flake Simulation::makeFlake(int screen, bool anywhere)
{
    std::uniform_real_distribution<double> u(0.0, 1.0);
    Flake f;
    // Pick a layer by share.
    const double pick = u(m_rng);
    double acc = 0;
    f.layer = 2;
    for (int l = 0; l < 3; ++l) {
        acc += Layers[l].share;
        if (pick < acc) {
            f.layer = static_cast<std::uint8_t>(l);
            break;
        }
    }
    const Layer &L = Layers[f.layer];
    const double k = u(m_rng);
    f.r = (L.rmin + (L.rmax - L.rmin) * k) * m_settings.flakeSize;
    f.terminalVy = L.speed * (0.75 + 0.5 * u(m_rng)) * (0.85 + 0.3 * k) * m_settings.fallSpeed;
    f.vy = f.terminalVy;
    const double depth = L.speed / 110.0;
    f.swayAmp = static_cast<float>((6 + 16 * u(m_rng)) * depth);
    f.swayFreq = static_cast<float>(0.4 + 0.9 * u(m_rng));
    f.phase = static_cast<float>(2 * M_PI * u(m_rng));
    f.alpha = static_cast<float>(L.alpha * (0.85 + 0.15 * u(m_rng)));
    f.volume = static_cast<float>(M_PI * f.r * f.r * 0.9);
    f.home = screen;
    if (screen >= 0 && screen < static_cast<int>(m_screens.size())) {
        const Rect &g = m_screens[screen].geometry;
        f.x = g.x - EdgeMargin + u(m_rng) * (g.w + 2 * EdgeMargin);
        f.y = anywhere ? g.y + (u(m_rng) * 2.0 - 1.0) * g.h : g.y - 10 - 50 * u(m_rng);
        if (m_settings.motion == Motion::Hover) {
            // Fireflies live in the air of their screen from the start.
            f.x = g.x + u(m_lookRng) * g.w;
            f.y = g.y + HoverMargin + u(m_lookRng) * std::max(1.0, m_screens[screen].groundY - g.y - 2 * HoverMargin);
        }
    }
    std::uniform_int_distribution<int> tint(0, int(Look::Palette.size()) - 1);
    f.tint = static_cast<std::uint8_t>(tint(m_lookRng));
    f.pulsePhase = static_cast<float>(u(m_lookRng));
    f.pulseRate = static_cast<float>(u(m_lookRng));
    return f;
}

void Simulation::respawn(Flake &f)
{
    f = makeFlake(f.home, false);
}

bool Simulation::spawnLoose(double gx, double gy, double volume, double vx, double vy, std::uint64_t from)
{
    if (m_looseCount >= Simulation::MaxLoose || volume <= 0) {
        if (volume > 0) {
            m_budget.dropped += volume;
        }
        return false;
    }
    std::uniform_real_distribution<double> u(0.0, 1.0);
    Flake f = makeFlake(0, false);
    f.loose = true;
    f.layer = 1;
    // Mostly powder grains, smaller than the flakes falling around; now and then a small clump that breaks
    // apart in the air a moment later.
    if (u(m_rng) < 0.3) {
        f.r = (1.7 + 0.8 * u(m_rng)) * m_settings.flakeSize;
        f.breakIn = static_cast<float>(0.12 + 0.3 * u(m_rng));
        f.alpha = 0.85f;
    } else {
        f.r = (0.55 + 0.85 * u(m_rng)) * m_settings.flakeSize;
        f.breakIn = 0;
        f.alpha = static_cast<float>(0.6 + 0.3 * u(m_rng));
    }
    f.volume = static_cast<float>(volume);
    f.from = from;
    f.x = gx + (u(m_rng) - 0.5) * 3.0;
    f.y = gy - u(m_rng) * 3.0;
    f.vx = vx * 0.7 + (u(m_rng) - 0.5) * 80.0;
    f.vy = vy * 0.7 - 30.0 * u(m_rng);
    // Clumps are dense and drop fast; light powder is braked by the air and drifts down a bit slower.
    f.terminalVy = (f.breakIn > 0 ? 150 + 80 * u(m_rng) : 60 + 60 * u(m_rng)) * m_settings.fallSpeed;
    f.swayAmp *= 0.8f;
    // home: the screen under the point, so it lands on the right ground and is removed at the right bottom (with
    // monitors stacked vertically several screens share the x; the one that contains the point wins)
    int byX = -1, byPoint = -1;
    for (int s = 0; s < static_cast<int>(m_screens.size()); ++s) {
        const Rect &g = m_screens[s].geometry;
        if (g.containsX(gx)) {
            byX = byX < 0 ? s : byX;
            if (byPoint < 0 && gy >= g.y && gy < g.bottom()) {
                byPoint = s;
            }
        }
    }
    if (byPoint >= 0 || byX >= 0) {
        f.home = byPoint >= 0 ? byPoint : byX;
    }
    m_flakes.push_back(f);
    ++m_looseCount;
    return true;
}

void Simulation::spill(const std::vector<Spill> &spills, double originX, double originY, double vx, double vy,
                       std::uint64_t from)
{
    std::uniform_real_distribution<double> u(0.0, 1.0);
    for (const Spill &s : spills) {
        const double volume = s.height * Drift::ColumnWidth;
        m_budget.spilled += volume;
        // Snow comes off a drift as fine powder: one loose grain carries ~ the volume of a small flake; small
        // spills spawn probabilistically so the total amount of snow is conserved on average.
        // A lump of more than MaxGrains grains spawns MaxGrains heavier ones (before, the rest simply vanished: most
        // of a tall drift, or of any drift at a small flake size).
        static constexpr int MaxGrains = 8;
        double unit = M_PI * 2.6 * 2.6 * m_settings.flakeSize * m_settings.flakeSize;
        double n = volume / unit;
        int whole = static_cast<int>(n);
        if (whole >= MaxGrains) {
            whole = MaxGrains;
            unit = volume / MaxGrains;
        } else if (u(m_rng) < n - whole) {
            ++whole;
        }
        m_budget.rounding += whole * unit - volume;
        for (int i = 0; i < whole; ++i) {
            spawnLoose(originX + s.x, originY - s.height * u(m_rng), unit, vx, vy, from);
        }
    }
}

void Simulation::setWindows(const std::vector<WindowInfo> &windows)
{
    for (auto &[id, st] : m_windows) {
        st.seen = false;
    }
    m_order.clear();
    for (const WindowInfo &w : windows) {
        auto it = m_windows.find(w.id);
        if (it == m_windows.end()) {
            WindowState st;
            st.rect = w.rect;
            st.drift = Drift(w.rect.w);
            st.shake.reset(w.rect.x, w.rect.y);
            it = m_windows.emplace(w.id, std::move(st)).first;
        }
        WindowState &st = it->second;
        if (st.drift.width() != w.rect.w) {
            const auto spills = st.drift.resize(w.rect.w);
            spill(spills, w.rect.x, w.rect.y, 0, 0);
        }
        st.rect = w.rect;
        st.seen = true;
        st.collects = w.collects;
        // A window pressed against the top of the screen (maximized, tiled) has no room for a drift: the snow
        // would lie off-screen and only its overhang and shadow would show, like dirt on the title bar.
        if (!roomAbove(w.rect)) {
            st.collects = false;
            m_budget.removed += st.drift.totalVolume();
            st.drift.clear();
        }
        if (w.occludes || w.collects) {
            m_order.push_back(w.id);
        }
    }
    // Windows that are neither visible nor carrying snow are forgotten.
    for (auto it = m_windows.begin(); it != m_windows.end();) {
        if (!it->second.seen && it->second.drift.empty()) {
            m_budget.removed += it->second.drift.totalVolume(); // crumbs below the "empty" threshold
            it = m_windows.erase(it);
        } else {
            ++it;
        }
    }
    computeVisibility();
}

void Simulation::computeVisibility()
{
    for (size_t i = 0; i < m_order.size(); ++i) {
        WindowState &st = m_windows[m_order[i]];
        st.visible.clear();
        if (st.rect.w <= 0) {
            continue;
        }
        std::vector<Segment> segs{{st.rect.x, st.rect.right()}};
        const double edge = st.rect.y;
        for (size_t j = i + 1; j < m_order.size() && !segs.empty(); ++j) {
            const Rect &a = m_windows[m_order[j]].rect;
            // A window above covers the edge if it spans the edge line.
            if (!(a.y <= edge && a.bottom() > edge - 1.0)) {
                continue;
            }
            std::vector<Segment> next;
            for (const Segment &s : segs) {
                if (a.right() <= s.left || a.x >= s.right) {
                    next.push_back(s);
                    continue;
                }
                if (a.x > s.left) {
                    next.push_back({s.left, a.x});
                }
                if (a.right() < s.right) {
                    next.push_back({a.right(), s.right});
                }
            }
            segs = std::move(next);
        }
        // An edge that lies on a hidden screen collects nothing.
        st.visible = std::move(segs);
    }
}

std::vector<Segment> Simulation::visibleTopEdge(std::uint64_t windowId) const
{
    auto it = m_windows.find(windowId);
    if (it == m_windows.end() || !it->second.seen) {
        return {};
    }
    return it->second.visible;
}

void Simulation::removeWindow(std::uint64_t id)
{
    auto it = m_windows.find(id);
    if (it == m_windows.end()) {
        return;
    }
    const WindowState &st = it->second;
    std::vector<Spill> all;
    for (int i = 0; i < static_cast<int>(st.drift.columns().size()); ++i) {
        const float h = st.drift.columns()[i];
        if (h > 0.0f) {
            all.push_back({(i + 0.5) * Drift::ColumnWidth, h});
        }
    }
    spill(all, st.rect.x, st.rect.y, 0, 0);
    m_windows.erase(it);
    m_order.erase(std::remove(m_order.begin(), m_order.end(), id), m_order.end());
}

double Simulation::bottomAt(double x, int home) const
{
    double bottom = -1e9;
    for (const ScreenInfo &s : m_screens) {
        if (s.geometry.containsX(x)) {
            bottom = std::max(bottom, s.geometry.bottom());
        }
    }
    if (bottom < -1e8 && home >= 0 && home < static_cast<int>(m_screens.size())) {
        bottom = m_screens[home].geometry.bottom();
    }
    return bottom;
}

bool Simulation::roomAbove(const Rect &r) const
{
    const double cx = r.x + r.w / 2.0;
    for (const ScreenInfo &sc : m_screens) {
        const Rect &g = sc.geometry;
        if (cx >= g.x && cx < g.right() && r.y >= g.y && r.y < g.y + g.h) {
            return r.y - g.y >= MinRoomAbove;
        }
    }
    return false; // the top edge is outside every screen
}

void Simulation::account(const Flake &f, double gain)
{
    if (!f.loose) {
        m_budget.fallen += f.volume * gain;
    } else if (gain <= 0) {
        m_budget.removed += f.volume;
    }
}

bool Simulation::tryLand(Flake &f, double prevBottom)
{
    const double bottom = f.y + f.r * 0.5;
    // The accumulation multiplier is for fresh snow only: a loose grain is snow that came off a drift and already
    // carries its real volume (multiplied again, a full or shaken window would feed the ones below many times over).
    const double gain = f.loose && m_settings.accumulation > 0 ? 1.0 : m_settings.accumulation;
    // Windows, topmost first: a flake hits the highest surface it crosses.
    for (auto it = m_order.rbegin(); it != m_order.rend(); ++it) {
        WindowState &st = m_windows[*it];
        if (!st.collects || (f.loose && f.from == *it)) {
            continue;
        }
        if (f.x < st.rect.x || f.x >= st.rect.right()) {
            continue;
        }
        const double local = f.x - st.rect.x;
        const double surface = st.rect.y - st.drift.heightAt(local);
        // A falling flake lands once it is in the snow, if it came from above the edge: a drift that grew around
        // it, or a pile it drifted into sideways, used to let it pass through the window onto the one below.
        // Loose grains start inside the drift they came off, so they land only when they cross the surface.
        const double above = f.loose ? surface : st.rect.y;
        if (prevBottom <= above && bottom > surface) {
            for (const Segment &s : st.visible) {
                if (f.x >= s.left && f.x < s.right) {
                    if (gain > 0) {
                        st.drift.add(local, f.volume * gain);
                    }
                    account(f, gain);
                    return true;
                }
            }
        }
    }
    if (m_settings.groundEnabled) {
        for (int s = 0; s < static_cast<int>(m_screens.size()); ++s) {
            const ScreenInfo &sc = m_screens[s];
            const double left = groundLeftOf(sc);
            if (sc.hidden || f.x < left || f.x >= left + groundWidthOf(sc)) {
                continue;
            }
            // A flake of a screen below this one (monitors stacked vertically) starts above its own screen, right
            // over this ground: it falls on through to its own screen instead of starving it.
            if (f.home >= 0 && f.home < static_cast<int>(m_screens.size()) && f.home != s
                && sc.groundY <= m_screens[f.home].geometry.y + 0.5) {
                continue;
            }
            const double local = f.x - left;
            const double surface = sc.groundY - m_ground[s].heightAt(local);
            const double above = f.loose ? surface : sc.groundY;
            if (prevBottom <= above && bottom > surface) {
                if (gain > 0) {
                    m_ground[s].add(local, f.volume * gain);
                }
                account(f, gain);
                return true;
            }
        }
    }
    return false;
}

void Simulation::step(double dt)
{
    if (dt <= 0) {
        return;
    }
    dt = std::min(dt, 0.05);
    m_time += dt;
    m_wind.step(dt);
    const double wind = m_wind.value();
    const double width = m_unionRight - m_unionLeft;

    for (size_t i = 0; i < m_flakes.size(); ++i) {
        Flake &f = m_flakes[i];
        const double prevBottom = f.y + f.r * 0.5;
        const double depth = Layers[f.layer].speed / 110.0;
        const double sway = f.swayAmp * f.swayFreq * std::cos(m_time * f.swayFreq + f.phase);
        if (!f.loose && m_settings.motion == Motion::Hover) {
            hover(f, dt, wind * depth);
            continue; // fireflies never land and never leave
        }
        if (f.loose) {
            // Thrown snow: gravity until it reaches terminal speed, horizontal speed relaxes to the wind.
            f.vy = std::min(f.terminalVy, f.vy + Gravity * dt);
            const double target = wind * depth;
            f.vx += (target - f.vx) * std::min(1.0, 2.0 * dt);
            f.x += (f.vx + sway * 0.3) * dt;
        } else {
            f.x += (wind * depth + sway) * dt;
        }
        f.y += f.vy * dt;

        if (width > 0) {
            if (f.x < m_unionLeft - EdgeMargin * 1.5) {
                f.x += width + EdgeMargin * 2;
            } else if (f.x > m_unionRight + EdgeMargin * 1.5) {
                f.x -= width + EdgeMargin * 2;
            }
        }

        if (f.loose && f.breakIn > 0) {
            f.breakIn -= static_cast<float>(dt);
            if (f.breakIn <= 0) {
                // The clump falls apart into a few powder grains that keep its motion.
                const double cx = f.x, cy = f.y, cvx = f.vx, cvy = f.vy, part = f.volume / 3.0;
                f.breakIn = 0;
                f.r = 0.9 * m_settings.flakeSize;
                f.volume = static_cast<float>(part);
                for (int k = 0; k < 2; ++k) {
                    if (m_looseCount >= Simulation::MaxLoose) {
                        // No room for more grains: the clump keeps the rest (it used to vanish).
                        m_flakes[i].volume = static_cast<float>(part * (3 - k));
                        break;
                    }
                    spawnLoose(cx, cy, part, cvx / 0.7, cvy / 0.7, m_flakes[i].from);
                    Flake &g = m_flakes.back();
                    if (g.breakIn > 0) { // a grain is never a clump again
                        g.breakIn = 0;
                        g.r = (0.55 + 0.85 * 0.5) * m_settings.flakeSize;
                    }
                }
            }
        }
        Flake &cur = m_flakes[i]; // spawnLoose may have reallocated the vector
        const bool landed = tryLand(cur, prevBottom);
        bool done = landed;
        if (!done && cur.y - cur.r > bottomAt(cur.x, cur.home) + 10) {
            done = true;
        }
        if (done) {
            if (cur.loose && !landed) {
                m_budget.fellOff += cur.volume;
            }
            if (cur.loose) {
                m_flakes[i] = m_flakes.back();
                m_flakes.pop_back();
                --m_looseCount;
                --i;
            } else {
                respawn(cur);
            }
        }
    }

    // Drifts: shaking, settling, melting.
    const double melt = m_settings.meltRate / 60.0;
    for (auto &[id, st] : m_windows) {
        if (st.seen) {
            st.shake.update(st.rect.x, st.rect.y, dt);
            const double frac = st.shake.shakeFraction(m_settings.shakeSensitivity, dt);
            if (frac > 0) {
                spill(st.drift.shake(frac), st.rect.x, st.rect.y, st.shake.velocityX(), st.shake.velocityY(), id);
            }
        }
        spill(st.drift.settle(dt, m_settings.maxDriftHeight), st.rect.x, st.rect.y, 0, 0);
        meltDrift(st.drift, dt, melt);
    }
    for (int s = 0; s < static_cast<int>(m_ground.size()); ++s) {
        // Ground snow does not slide off the screen edges: settle only for shape, clamp to the max.
        for (const Spill &sp : m_ground[s].settle(dt, m_settings.maxGroundHeight)) {
            m_budget.removed += sp.height * Drift::ColumnWidth;
        }
        meltDrift(m_ground[s], dt, melt);
    }
}

void Simulation::hover(Flake &f, double dt, double wind)
{
    // A slow, looping, random-looking flight: two incommensurate sines per axis with the flake's own phase and tempo.
    const double speed = 22.0 * m_settings.fallSpeed * (0.6 + 0.8 * f.swayFreq / 1.3);
    const double t = m_time * (0.35 + 0.4 * f.swayFreq);
    const double vx = std::sin(t + f.phase) + 0.6 * std::sin(2.3 * t + 1.7 * f.phase);
    const double vy = std::cos(0.8 * t + 2.3 * f.phase) + 0.6 * std::sin(1.9 * t + 0.6 * f.phase);
    f.x += (vx * speed + wind * 0.25) * dt;
    f.y += vy * speed * 0.7 * dt;
    f.vy = 0;

    const double width = m_unionRight - m_unionLeft;
    if (width > 0) {
        if (f.x < m_unionLeft - EdgeMargin) {
            f.x += width + EdgeMargin * 2;
        } else if (f.x > m_unionRight + EdgeMargin) {
            f.x -= width + EdgeMargin * 2;
        }
    }
    // The screen it flies over now is its home (the wind carries fireflies across monitors). Stacked monitors share
    // x, so the current home wins while it still covers x.
    const bool stays = f.home >= 0 && f.home < static_cast<int>(m_screens.size()) && m_screens[f.home].geometry.containsX(f.x);
    for (int s = 0; !stays && s < static_cast<int>(m_screens.size()); ++s) {
        if (!m_screens[s].hidden && m_screens[s].geometry.containsX(f.x)) {
            f.home = s;
            break;
        }
    }
    if (f.home >= 0 && f.home < static_cast<int>(m_screens.size())) {
        const ScreenInfo &sc = m_screens[f.home];
        const double top = sc.geometry.y + HoverMargin, bottom = sc.groundY - HoverMargin;
        f.y = std::clamp(f.y, top, std::max(top, bottom));
    }
}

void Simulation::meltDrift(Drift &d, double dt, double rate)
{
    if (rate <= 0) {
        return;
    }
    const double before = d.totalVolume();
    d.melt(dt, rate);
    m_budget.melted += before - d.totalVolume();
}

void Simulation::shakeAll()
{
    for (auto &[id, st] : m_windows) {
        spill(st.drift.shake(1.0), st.rect.x, st.rect.y, 0, -60, id);
    }
}

void Simulation::clearAll()
{
    for (auto &[id, st] : m_windows) {
        m_budget.removed += st.drift.totalVolume();
        st.drift.clear();
    }
    for (Drift &g : m_ground) {
        m_budget.removed += g.totalVolume();
        g.clear();
    }
    for (const Flake &f : m_flakes) {
        m_budget.removed += f.loose ? f.volume : 0.0f;
    }
    m_flakes.erase(std::remove_if(m_flakes.begin(), m_flakes.end(),
                                  [](const Flake &f) {
                                      return f.loose;
                                  }),
                   m_flakes.end());
    m_looseCount = 0;
}

const Drift *Simulation::drift(std::uint64_t windowId) const
{
    auto it = m_windows.find(windowId);
    return it == m_windows.end() ? nullptr : &it->second.drift;
}

const Drift *Simulation::ground(int screenIndex) const
{
    if (screenIndex < 0 || screenIndex >= static_cast<int>(m_ground.size())) {
        return nullptr;
    }
    return &m_ground[screenIndex];
}

Stats Simulation::stats() const
{
    Stats s;
    for (const Flake &f : m_flakes) {
        (f.loose ? s.loose : s.flakes)++;
    }
    for (const auto &[id, st] : m_windows) {
        if (!st.drift.empty()) {
            ++s.drifts;
            s.driftVolume += st.drift.totalVolume();
            s.maxDriftHeight = std::max(s.maxDriftHeight, st.drift.maxHeight());
        }
    }
    for (const Drift &g : m_ground) {
        s.groundVolume += g.totalVolume();
    }
    return s;
}

} // namespace Snowfall
