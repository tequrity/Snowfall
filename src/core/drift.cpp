#include "drift.h"

#include <algorithm>
#include <cmath>

namespace Snowfall
{

namespace
{
int columnsFor(double width)
{
    return std::max(1, static_cast<int>(std::ceil(width / Drift::ColumnWidth)));
}
// Maximum height difference between neighbours (angle of repose ~ 40 degrees).
constexpr double MaxStep = Drift::ColumnWidth * 0.6;
} // namespace

Drift::Drift(double width)
    : m_width(std::max(0.0, width))
    , m_h(columnsFor(m_width), 0.0f)
{
}

std::vector<Spill> Drift::resize(double width)
{
    std::vector<Spill> spills;
    width = std::max(0.0, width);
    if (std::abs(width - m_width) < 0.5 && !m_h.empty()) {
        m_width = width;
        return spills;
    }
    const int n = columnsFor(width);
    if (empty() || m_h.empty()) {
        m_width = width;
        m_h.assign(n, 0.0f);
        return spills;
    }
    std::vector<float> next(n, 0.0f);
    if (width < m_width) {
        // Window got narrower: snow above the cut-off part falls down.
        const int keep = n;
        for (int i = 0; i < static_cast<int>(m_h.size()); ++i) {
            if (i < keep) {
                next[i] = m_h[i];
            } else if (m_h[i] > 0.05f) {
                spills.push_back({(i + 0.5) * ColumnWidth, m_h[i]});
            }
        }
    } else {
        for (int i = 0; i < n; ++i) {
            next[i] = i < static_cast<int>(m_h.size()) ? m_h[i] : 0.0f;
        }
    }
    m_h = std::move(next);
    m_width = width;
    return spills;
}

double Drift::heightAt(double x) const
{
    if (m_h.empty() || x < 0 || x > m_width) {
        return 0.0;
    }
    const double f = x / ColumnWidth - 0.5;
    const int i0 = std::clamp(static_cast<int>(std::floor(f)), 0, static_cast<int>(m_h.size()) - 1);
    const int i1 = std::min(i0 + 1, static_cast<int>(m_h.size()) - 1);
    const double t = std::clamp(f - i0, 0.0, 1.0);
    return m_h[i0] * (1.0 - t) + m_h[i1] * t;
}

double Drift::maxHeight() const
{
    return m_h.empty() ? 0.0 : *std::max_element(m_h.begin(), m_h.end());
}

double Drift::totalVolume() const
{
    double v = 0;
    for (float h : m_h) {
        v += h;
    }
    return v * ColumnWidth;
}

bool Drift::empty() const
{
    return std::all_of(m_h.begin(), m_h.end(), [](float h) {
        return h <= 0.01f;
    });
}

void Drift::add(double x, double volume)
{
    if (m_h.empty() || volume <= 0 || x < 0 || x > m_width) {
        return;
    }
    // Spread over seven columns (binomial weights) so piles look rounded, not spiky.
    static constexpr int R = 3;
    static constexpr double W[2 * R + 1] = {1, 6, 15, 20, 15, 6, 1};
    const int c = std::clamp(static_cast<int>(x / ColumnWidth), 0, static_cast<int>(m_h.size()) - 1);
    const double h = volume / ColumnWidth;
    const int n = static_cast<int>(m_h.size());
    double wsum = 0;
    for (int k = -R; k <= R; ++k) {
        if (c + k >= 0 && c + k < n) {
            wsum += W[k + R];
        }
    }
    for (int k = -R; k <= R; ++k) {
        if (c + k >= 0 && c + k < n) {
            m_h[c + k] += static_cast<float>(h * W[k + R] / wsum);
        }
    }
}

std::vector<Spill> Drift::settle(double dt, double maxH)
{
    std::vector<Spill> spills;
    const int n = static_cast<int>(m_h.size());
    if (n == 0) {
        return spills;
    }
    // Slow diffusion: snow settles into a smooth blanket (volume preserving, no flux through the ends).
    {
        const double k = std::min(0.24, 1.5 * dt);
        float prev = m_h[0];
        for (int i = 0; i < n; ++i) {
            const float cur = m_h[i];
            const float next = i + 1 < n ? m_h[i + 1] : cur;
            m_h[i] = static_cast<float>(cur + k * (prev - 2.0 * cur + next));
            prev = cur;
        }
    }
    // Flow fraction per step; a few iterations keep it stable at any frame rate.
    const double flow = std::min(0.5, 6.0 * dt);
    for (int iter = 0; iter < 2; ++iter) {
        for (int i = 0; i + 1 < n; ++i) {
            const double diff = m_h[i] - m_h[i + 1];
            if (std::abs(diff) > MaxStep) {
                const double move = (std::abs(diff) - MaxStep) * flow * 0.5 * (diff > 0 ? 1 : -1);
                m_h[i] -= static_cast<float>(move);
                m_h[i + 1] += static_cast<float>(move);
            }
        }
    }
    // Ends: nothing holds the snow beyond the edge, so near each end the pile can be at most as tall
    // as the angle of repose allows; the rest slides off over the edge.
    for (int i = 0; i < n; ++i) {
        const double fromEdge = std::min(i, n - 1 - i) + 0.5;
        const double cap = fromEdge * MaxStep;
        if (cap < maxH && m_h[i] > cap) {
            const double off = m_h[i] - cap;
            m_h[i] = static_cast<float>(cap);
            spills.push_back({i < n / 2 ? -ColumnWidth : m_width + ColumnWidth, off});
        }
    }
    for (int i = 0; i < n; ++i) {
        if (m_h[i] > maxH) {
            const double off = m_h[i] - maxH;
            m_h[i] = static_cast<float>(maxH);
            spills.push_back({(i + 0.5) * ColumnWidth, off});
        }
    }
    return spills;
}

void Drift::melt(double dt, double rate)
{
    const float d = static_cast<float>(std::max(0.0, rate) * dt);
    for (float &h : m_h) {
        h = std::max(0.0f, h - d);
    }
}

std::vector<Spill> Drift::shake(double fraction)
{
    std::vector<Spill> spills;
    fraction = std::clamp(fraction, 0.0, 1.0);
    if (fraction <= 0) {
        return spills;
    }
    for (int i = 0; i < static_cast<int>(m_h.size()); ++i) {
        const double off = m_h[i] * fraction;
        if (off > 0.02) {
            m_h[i] -= static_cast<float>(off);
            spills.push_back({(i + 0.5) * ColumnWidth, off});
        }
        if (m_h[i] < 0.05f) {
            m_h[i] = 0.0f;
        }
    }
    return spills;
}

void Drift::clear()
{
    std::fill(m_h.begin(), m_h.end(), 0.0f);
}

} // namespace Snowfall
