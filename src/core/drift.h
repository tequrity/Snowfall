// A snow drift lying on a horizontal edge (top of a window, top of the panel / screen bottom).
// Heights are stored per column, relative to the edge's left end.
#pragma once

#include <vector>

namespace Snowfall
{

/// A lump of snow that left the drift (fell off an edge, was shaken off, melted away is not a spill).
struct Spill {
    double x;      // local x (px from the left end of the edge)
    double height; // how much height (px) the lump represents
};

class Drift
{
public:
    static constexpr double ColumnWidth = 2.0;

    Drift() = default;
    explicit Drift(double width);

    double width() const
    {
        return m_width;
    }
    /// Change edge width, keeping snow proportionally (columns resampled).
    /// Snow that no longer fits is returned as spills.
    std::vector<Spill> resize(double width);

    /// Height at local x (linear interpolation between columns). 0 outside the edge.
    double heightAt(double x) const;
    double maxHeight() const;
    double totalVolume() const; // sum of heights * column width (px^2)
    bool empty() const;

    /// Add snow with the given volume (px^2) centred at local x.
    void add(double x, double volume);

    /// Settle the pile: slopes steeper than the angle of repose flow down;
    /// snow flowing over either end leaves as spills. Heights above maxH are cut off as spills.
    std::vector<Spill> settle(double dt, double maxH);

    /// Melt evenly: remove rate px per second from every column.
    void melt(double dt, double rate);

    /// Shake off a fraction (0..1) of every column; returns the snow that came off.
    std::vector<Spill> shake(double fraction);

    void clear();

    const std::vector<float> &columns() const
    {
        return m_h;
    }

private:
    double m_width = 0.0;
    std::vector<float> m_h;
};

} // namespace Snowfall
