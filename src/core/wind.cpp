#include "wind.h"

#include <algorithm>
#include <cmath>

namespace Snowfall
{

Wind::Wind(unsigned seed)
    : m_rng(seed)
{
    std::uniform_real_distribution<double> phase(0.0, 2.0 * M_PI);
    for (double &p : m_phase) {
        p = phase(m_rng);
    }
    m_time = std::uniform_real_distribution<double>(0.0, 1000.0)(m_rng);
}

void Wind::configure(double strength, double gustiness, double direction)
{
    m_strength = std::max(0.0, strength);
    m_gustiness = std::clamp(gustiness, 0.0, 1.0);
    m_direction = std::clamp(direction, -1.0, 1.0);
}

double Wind::bound() const
{
    // base drift + slow swing + strongest possible gust
    return m_strength * (std::abs(m_direction) + 0.8 + 2.0 * m_gustiness) + 1e-6;
}

void Wind::step(double dt)
{
    if (dt <= 0) {
        return;
    }
    m_time += dt;
    const double t = m_time;

    // Slow swing: sum of incommensurate sines, normalised to [-1, 1].
    const double swing = (0.55 * std::sin(t * 0.050 + m_phase[0]) + 0.30 * std::sin(t * 0.131 + m_phase[1])
                          + 0.15 * std::sin(t * 0.370 + m_phase[2]));
    // Without a preferred direction the wind swings both ways; with one it mostly blows that way.
    const double swingAmp = 0.8 * (1.0 - 0.5 * std::abs(m_direction));
    const double base = m_strength * (m_direction + swingAmp * swing);

    // Random gusts: decide every few seconds, ramp smoothly (attack fast, decay slow).
    m_gustTimer -= dt;
    if (m_gustTimer <= 0) {
        std::uniform_real_distribution<double> u(0.0, 1.0);
        m_gustTimer = 1.5 + 4.0 * u(m_rng);
        if (u(m_rng) < m_gustiness) {
            const double sign = m_direction != 0 ? (m_direction > 0 ? 1.0 : -1.0) : (u(m_rng) < 0.5 ? -1.0 : 1.0);
            m_gustTarget = sign * m_strength * 2.0 * m_gustiness * (0.4 + 0.6 * u(m_rng));
        } else {
            m_gustTarget = 0.0;
        }
    }
    const double rate = std::abs(m_gustTarget) > std::abs(m_gust) ? 1.6 : 0.5;
    m_gust += (m_gustTarget - m_gust) * std::min(1.0, rate * dt);

    m_value = std::clamp(base + m_gust, -bound(), bound());
}

} // namespace Snowfall
