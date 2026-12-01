// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

namespace adv {

/** Where 2.0 keeps config.json and chat.json (per-user, writable). */
[[nodiscard]] QString defaultDataDir();

/** config.json of an installed v1 (Electron) app, or empty if none. */
[[nodiscard]] QString findV1Config();

/**
 * First run of 2.0: if configPath does not exist but a v1 config does, copy
 * it there (ConfigStore migrates it on load and keeps the v1 original).
 * @return the v1 path that was imported, or empty.
 */
QString importV1ConfigIfFirstRun(const QString &configPath);

} // namespace adv
