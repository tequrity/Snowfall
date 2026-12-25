// Detects shaking / jerky dragging of a window from its position over time.
#pragma once

namespace Snowfall
{

class ShakeDetector
{
public:
    /// Feed the window's current top-left position. dt = seconds since the previous call.
    void update(double x, double y, double dt);
    void reset(double x, double y);

    double velocityX() const
    {
        return m_vx;
    }
    double velocityY() const
    {
        return m_vy;
    }
    /// Smoothed acceleration magnitude, px/s^2.
    double acceleration() const
    {
        return m_acc;
    }

    /// Acceleration above which snow starts to fall off, for sensitivity 0..1.
    static double threshold(double sensitivity);
    /// Fraction of the drift (0..1) that comes off during this frame of length dt.
    double shakeFraction(double sensitivity, double dt) const;

private:
    bool m_valid = false;
    double m_x = 0, m_y = 0;
    double m_vx = 0, m_vy = 0;
    double m_acc = 0;
};

} // namespace Snowfall
