// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "config/appconfig.h"

#include <QString>

namespace adv {

/**
 * Loads and saves config.json safely.
 *
 *  - Writes are atomic (QSaveFile): a crash mid-write never leaves a
 *    half-written file.
 *  - The previous kBackups versions are kept as config.json.1 ... .N.
 *  - A v1 file is migrated on load; the original is kept as config.v1.json
 *    the first time a v2 file replaces it.
 *  - An unreadable file is renamed to config.json.corrupt-<time> and the
 *    newest readable backup is used instead, so a bad file never stops the
 *    app from starting.
 */
class ConfigStore {
public:
    static constexpr int kBackups = 3;

    struct LoadResult {
        AppConfig config;
        bool migratedFromV1 = false;
        bool restoredFromBackup = false;
        bool createdDefault = false;
        QString warning; ///< human-readable, empty if all went well
    };

    explicit ConfigStore(QString path);

    [[nodiscard]] const QString &path() const { return m_path; }

    [[nodiscard]] LoadResult load();
    /** @return false and sets errorString() on failure; the old file stays intact. */
    bool save(const AppConfig &config);
    [[nodiscard]] QString errorString() const { return m_error; }

private:
    QString m_path;
    QString m_error;
    bool m_pendingV1Backup = false;
};

} // namespace adv
