// The hidden `snowfall update-e2e` command of updater end-to-end test builds (CMake SNOWFALL_UPDATE_E2E=ON only;
// tests/update-e2e drives it). Never part of a package.
#pragma once

#include <QStringList>

namespace Snowfall
{
/// Opens the real settings window off screen and drives its update controls: `check` (the Check button), `install`
/// (Check, then the Update button when it offers an install), `auto` (the daily background check with the stored
/// settings). Prints one line `E2E-RESULT <json>` on stdout: the updater's signals, the status line and the button.
int runUpdateE2E(const QStringList &args);
} // namespace Snowfall
