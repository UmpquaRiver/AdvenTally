// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

/**
 * Application log: every qDebug/qInfo/qWarning line goes to stderr (as
 * before) and to a size-rotated file in the data folder.
 * Thread-safe (the core logs from its own thread).
 */
namespace LogSink {

inline constexpr qint64 kMaxFileBytes = 1024 * 1024;
inline constexpr int kKeepFiles = 3;   ///< adventally.log.1 .. .3

/** Install the message handler. logDir empty: no file, stderr only. */
void install(const QString &logDir);
/** Restore the previous handler and close the file. */
void uninstall();

} // namespace LogSink
