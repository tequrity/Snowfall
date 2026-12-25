// Which window sources to try, in order, for a session environment. Pure, so the rules are unit tested.
#pragma once

#include <QProcessEnvironment>
#include <QStringList>

#include <functional>
#include <memory>

namespace Snowfall::Linux
{

class WindowSource;

/// Names ("hyprland", "sway", "kwin", "gnome", "x11"), best first; "none" is always last.
/// SNOWFALL_WINDOW_SOURCE=<name> puts that one first (and alone, apart from "none").
QStringList windowSourceOrder(const QProcessEnvironment &env);

/// A source by name (nullptr for an unknown name).
std::unique_ptr<WindowSource> makeWindowSource(const QString &name);

/// detectWindowSource() with an injectable factory (tests).
std::unique_ptr<WindowSource> detectWindowSource(const QProcessEnvironment &env,
                                                 const std::function<std::unique_ptr<WindowSource>(const QString &)> &make,
                                                 QStringList *log);

} // namespace Snowfall::Linux
