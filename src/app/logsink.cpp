// SPDX-License-Identifier: GPL-3.0-or-later
#include "logsink.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>

#include <cstdio>
#include <deque>

using namespace Qt::StringLiterals;

namespace LogSink {

namespace {

struct State {
    QMutex mutex;
    QtMessageHandler previous = nullptr;
    QFile file;
    std::deque<QString> ring;
};

State &state()
{
    static State s;
    return s;
}

const char *levelName(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg: return "debug";
    case QtInfoMsg: return "info";
    case QtWarningMsg: return "warning";
    case QtCriticalMsg: return "critical";
    case QtFatalMsg: return "fatal";
    }
    return "?";
}

void rotate(State &s)
{
    const QString path = s.file.fileName();
    s.file.close();
    QFile::remove(u"%1.%2"_s.arg(path).arg(kKeepFiles));
    for (int i = kKeepFiles - 1; i >= 1; --i)
        QFile::rename(u"%1.%2"_s.arg(path).arg(i), u"%1.%2"_s.arg(path).arg(i + 1));
    QFile::rename(path, path + u".1"_s);
    s.file.setFileName(path);
    (void)s.file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
}

void handler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    const QString line = u"%1 %2 %3: %4"_s.arg(QDateTime::currentDateTime().toString(Qt::ISODateWithMs),
                                              QString::fromLatin1(levelName(type)),
                                              QString::fromLatin1(context.category ? context.category : "default"),
                                              message);
    State &s = state();
    {
        QMutexLocker lock(&s.mutex);
        s.ring.push_back(line);
        while (s.ring.size() > static_cast<std::size_t>(kRingLines))
            s.ring.pop_front();
        if (s.file.isOpen()) {
            s.file.write(line.toUtf8());
            s.file.write("\n");
            s.file.flush();
            if (s.file.size() > kMaxFileBytes)
                rotate(s);
        }
    }
    if (s.previous)
        s.previous(type, context, message);
    else
        std::fprintf(stderr, "%s\n", qPrintable(line));
}

} // namespace

void install(const QString &logDir)
{
    State &s = state();
    {
        QMutexLocker lock(&s.mutex);
        if (!logDir.isEmpty() && QDir().mkpath(logDir)) {
            s.file.setFileName(QDir(logDir).filePath(u"adventally.log"_s));
            if (s.file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text) && s.file.size() > kMaxFileBytes)
                rotate(s);
        }
    }
    s.previous = qInstallMessageHandler(handler);
}

void uninstall()
{
    State &s = state();
    qInstallMessageHandler(s.previous);
    QMutexLocker lock(&s.mutex);
    s.file.close();
}

QStringList recentLines()
{
    State &s = state();
    QMutexLocker lock(&s.mutex);
    return {s.ring.begin(), s.ring.end()};
}

QString logFilePath()
{
    State &s = state();
    QMutexLocker lock(&s.mutex);
    return s.file.fileName();
}

} // namespace LogSink
