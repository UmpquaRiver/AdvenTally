// SPDX-License-Identifier: GPL-3.0-or-later
#include "config/configstore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSaveFile>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcConfig, "adventally.config")

namespace adv {

namespace {

struct Parsed {
    std::optional<AppConfig> config;
    bool wasV1 = false;
    QString error;
};

Parsed parseFile(const QString &path)
{
    Parsed p;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        p.error = f.errorString();
        return p;
    }
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        p.error = err.error != QJsonParseError::NoError ? err.errorString() : u"not a JSON object"_s;
        return p;
    }
    const QJsonObject obj = doc.object();
    if (isV1Config(obj)) {
        p.wasV1 = true;
        p.config = migrateV1(obj);
        return p;
    }
    p.config = configFromJson(obj, &p.error);
    return p;
}

QString backupPath(const QString &path, int n)
{
    return u"%1.%2"_s.arg(path).arg(n);
}

} // namespace

ConfigStore::ConfigStore(QString path) : m_path(std::move(path)) {}

ConfigStore::LoadResult ConfigStore::load()
{
    LoadResult result;
    if (!QFileInfo::exists(m_path)) {
        result.config = defaultConfig();
        result.createdDefault = true;
        return result;
    }

    Parsed main = parseFile(m_path);
    if (main.config) {
        result.config = *main.config;
        result.migratedFromV1 = main.wasV1;
        m_pendingV1Backup = main.wasV1;
        return result;
    }

    // Keep the bad file for inspection, then fall back to the newest good backup.
    const QString corrupt = u"%1.corrupt-%2"_s.arg(
        m_path, QDateTime::currentDateTime().toString(u"yyyyMMdd-HHmmss"_s));
    QFile::rename(m_path, corrupt);
    result.warning = u"config.json could not be read (%1); it was kept as %2."_s.arg(main.error, corrupt);
    qCWarning(lcConfig).noquote() << result.warning;

    for (int n = 1; n <= kBackups; ++n) {
        Parsed b = parseFile(backupPath(m_path, n));
        if (b.config) {
            result.config = *b.config;
            result.restoredFromBackup = true;
            result.warning += u" Restored backup %1."_s.arg(n);
            return result;
        }
    }
    result.config = defaultConfig();
    result.createdDefault = true;
    result.warning += u" No usable backup; starting with an empty configuration."_s;
    return result;
}

bool ConfigStore::save(const AppConfig &config)
{
    m_error.clear();
    const QFileInfo info(m_path);
    if (!QDir().mkpath(info.absolutePath())) {
        m_error = u"cannot create directory %1"_s.arg(info.absolutePath());
        return false;
    }

    if (QFileInfo::exists(m_path)) {
        if (m_pendingV1Backup) {
            const QString v1 = info.absoluteDir().filePath(u"config.v1.json"_s);
            if (!QFileInfo::exists(v1))
                QFile::copy(m_path, v1);
        } else {
            // Rotate: .N-1 -> .N, ..., current -> .1
            QFile::remove(backupPath(m_path, kBackups));
            for (int n = kBackups - 1; n >= 1; --n)
                QFile::rename(backupPath(m_path, n), backupPath(m_path, n + 1));
            QFile::copy(m_path, backupPath(m_path, 1));
        }
    }

    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly)) {
        m_error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(configToJson(config)).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        m_error = f.errorString();
        return false;
    }
    m_pendingV1Backup = false;
    return true;
}

} // namespace adv
