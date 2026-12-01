// SPDX-License-Identifier: GPL-3.0-or-later
#include "config/paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace adv {

QString defaultDataDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
}

QString findV1Config()
{
    // Electron's userData directory, for the packaged ("AdvenTally") and
    // development ("adventally") app names.
    QString base;
#if defined(Q_OS_WIN)
    base = qEnvironmentVariable("APPDATA");
#elif defined(Q_OS_MACOS)
    base = QDir::homePath() + u"/Library/Application Support"_s;
#else
    base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty())
        base = QDir::homePath() + u"/.config"_s;
#endif
    if (base.isEmpty())
        return {};
    for (const auto &name : {u"AdvenTally"_s, u"adventally"_s}) {
        const QString path = QDir(base).filePath(name + u"/config.json"_s);
        if (QFileInfo(path).isFile())
            return path;
    }
    return {};
}

QString importV1ConfigIfFirstRun(const QString &configPath)
{
    if (QFileInfo::exists(configPath))
        return {};
    const QString v1 = findV1Config();
    if (v1.isEmpty() || QFileInfo(v1).absoluteFilePath() == QFileInfo(configPath).absoluteFilePath())
        return {};
    QDir().mkpath(QFileInfo(configPath).absolutePath());
    return QFile::copy(v1, configPath) ? v1 : QString();
}

} // namespace adv
