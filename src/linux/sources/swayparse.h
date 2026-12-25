// Sway / i3 IPC replies (get_tree, get_workspaces, get_outputs) → DesktopSnapshot. Pure: unit tested with recorded JSON.
#pragma once

#include "windowsource.h"

#include <QJsonArray>
#include <QJsonObject>

namespace Snowfall::Linux
{

/// Stacking per workspace: tiling windows, then floating ones in sway's floating order (the raised one last),
/// then fullscreen ones. Windows on hidden workspaces, the scratchpad and hidden tabs are onCurrentDesktop = false.
/// The frame includes the title bar (sway reports it in deco_rect, outside rect).
DesktopSnapshot parseSway(const QJsonObject &tree, const QJsonArray &workspaces, const QJsonArray &outputs);

} // namespace Snowfall::Linux
