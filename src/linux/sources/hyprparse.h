// Hyprland IPC replies (j/clients, j/monitors, j/activewindow) → DesktopSnapshot. Pure: unit tested with recorded JSON.
#pragma once

#include "windowsource.h"

#include <QJsonArray>
#include <QJsonObject>

namespace Snowfall::Linux
{

/// Stacking: tiled below floating, inside each group the most recently focused (lowest focusHistoryID) on top,
/// fullscreen windows above all. Monitor sizes are divided by their scale (Hyprland's client coordinates are logical).
DesktopSnapshot parseHyprland(const QJsonArray &clients, const QJsonArray &monitors, const QJsonObject &activeWindow);

} // namespace Snowfall::Linux
