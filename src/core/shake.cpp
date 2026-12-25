#include "shake.h"

#include <algorithm>
#include <cmath>

namespace Snowfall
{

void ShakeDetector::reset(double x, double y)
{
    m_valid = true;
    m_x = x;
    m_y = y;
    m_vx = m_vy = m_acc = 0;
}

void ShakeDetector::update(double x, double y, double dt)
{
    if (!m_valid) {
        reset(x, y);
        return;
    }
    if (dt <= 1e-4) {
        return;
    }
    dt = std::min(dt, 0.1);
    const double rawVx = (x - m_x) / dt;
    const double rawVy = (y - m_y) / dt;
    m_x = x;
    m_y = y;

    // Velocity: exponential smoothing with ~25 ms time constant (pointer input is noisy per frame).
    const double kv = 1.0 - std::exp(-dt / 0.025);
    const double vx = m_vx + (rawVx - m_vx) * kv;
    const double vy = m_vy + (rawVy - m_vy) * kv;
    const double rawAcc = std::hypot(vx - m_vx, vy - m_vy) / dt;
    m_vx = vx;
    m_vy = vy;

    // Acceleration: rises quickly, decays over ~80 ms so one jerk is not lost between frames.
    if (rawAcc > m_acc) {
        m_acc += (rawAcc - m_acc) * (1.0 - std::exp(-dt / 0.015));
    } else {
        m_acc += (rawAcc - m_acc) * (1.0 - std::exp(-dt / 0.08));
    }
}

double ShakeDetector::threshold(double sensitivity)
{
    sensitivity = std::clamp(sensitivity, 0.0, 1.0);
    // 0 -> very hard shake needed, 1 -> a brisk drag is enough.
    return 14000.0 * std::pow(0.12, sensitivity); // 14000 .. 1680 px/s^2
}

double ShakeDetector::shakeFraction(double sensitivity, double dt) const
{
    const double thr = threshold(sensitivity);
    if (m_acc <= thr) {
        return 0.0;
    }
    const double over = std::min(1.0, (m_acc - thr) / (2.0 * thr));
    // At full strength roughly 90 % of the snow comes off within ~0.15 s.
    return std::clamp(over * dt * 15.0, 0.0, 1.0);
}

} // namespace Snowfall
