// Smooth, gusty wind. Pure logic, no Qt GUI / KWin dependencies.
#pragma once

#include <random>

namespace Snowfall
{

class Wind
{
public:
    explicit Wind(unsigned seed = std::random_device{}());

    /// strength: px/s; gustiness: 0..1; direction: -1..1 (0 = swings both ways).
    void configure(double strength, double gustiness, double direction);
    void step(double dt);

    /// Current horizontal wind speed in px/s (positive = to the right).
    double value() const
    {
        return m_value;
    }
    /// Hard upper bound of |value()| for the current configuration.
    double bound() const;

private:
    std::mt19937 m_rng;
    double m_strength = 25.0;
    double m_gustiness = 0.5;
    double m_direction = 0.0;
    double m_time = 0.0;
    double m_phase[3] = {0, 0, 0};
    double m_gust = 0.0;       // current gust contribution, px/s
    double m_gustTarget = 0.0; // gust we are ramping towards
    double m_gustTimer = 0.0;  // time until the next gust decision
    double m_value = 0.0;
};

} // namespace Snowfall
