// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringList>

/**
 * Application log: every qDebug/qInfo/qWarning line goes to stderr (as
 * before), to a size-rotated file in the data folder, and to a small
 * in-memory ring for the Settings screen and the diagnostics export.
 * Thread-safe (the core logs from its own thread).
 */
namespace LogSink {

inline constexpr qint64 kMaxFileBytes = 1024 * 1024;
inline constexpr int kKeepFiles = 3;   ///< adventally.log.1 .. .3
inline constexpr int kRingLines = 1000;

/** Install the message handler. logDir empty: no file, ring and stderr only. */
void install(const QString &logDir);
/** Restore the previous handler and close the file. */
void uninstall();

[[nodiscard]] QStringList recentLines();
[[nodiscard]] QString logFilePath();

} // namespace LogSink
