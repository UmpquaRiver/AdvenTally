// SPDX-License-Identifier: GPL-3.0-or-later
#include "comms/messageservice.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSaveFile>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcChat, "adventally.chat")

namespace adv {

namespace {

QJsonObject toWire(const ChatMessage &m)
{
    const bool controller = m.from == ChatMessage::From::Controller;
    QJsonValue camera = QJsonValue::Null;
    if (controller)
        camera = m.target ? QJsonValue(*m.target) : QJsonValue(u"all"_s);
    QJsonArray acked;
    for (int s : m.ackedBy)
        acked.append(s);
    return QJsonObject{
        {"id"_L1, m.id},
        {"text"_L1, m.text},
        {"from"_L1, controller ? u"controller"_s : u"operator"_s},
        {"camera"_L1, camera},
        {"operatorCamera"_L1, controller ? QJsonValue(QJsonValue::Null) : QJsonValue(m.operatorStation)},
        {"createdAt"_L1, m.createdAtMs},
        {"ackedBy"_L1, acked},
    };
}

std::optional<ChatMessage> fromWire(const QJsonObject &o)
{
    ChatMessage m;
    m.id = o.value("id"_L1).toInteger();
    m.text = o.value("text"_L1).toString();
    if (m.id <= 0 || m.text.isEmpty())
        return std::nullopt;
    m.from = o.value("from"_L1).toString() == "operator"_L1 ? ChatMessage::From::Operator
                                                             : ChatMessage::From::Controller;
    const QJsonValue camera = o.value("camera"_L1);
    if (camera.isDouble())
        m.target = camera.toInt();
    m.operatorStation = o.value("operatorCamera"_L1).toInt();
    m.createdAtMs = o.value("createdAt"_L1).toInteger();
    for (const auto &a : o.value("ackedBy"_L1).toArray())
        m.ackedBy.append(a.toInt());
    return m;
}

} // namespace

MessageService::MessageService(QString storagePath, QObject *parent)
    : QObject(parent), m_path(std::move(storagePath)),
      m_clock([] { return QDateTime::currentMSecsSinceEpoch(); }),
      m_saveTimer(this)
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(300);
    connect(&m_saveTimer, &QTimer::timeout, this, &MessageService::flush);
    load();
}

MessageService::~MessageService()
{
    if (m_saveTimer.isActive())
        flush();
}

QString MessageService::normalizeText(const QString &text)
{
    QString t = text.left(kChatMaxTextLength);
    if (t.size() == kChatMaxTextLength && t.back().isHighSurrogate())
        t.chop(1);
    return t.trimmed();
}

QList<qint64> MessageService::sendFromController(const std::optional<QList<int>> &targets, const QString &text)
{
    const QString t = normalizeText(text);
    QList<qint64> ids;
    if (t.isEmpty())
        return ids;

    QList<std::optional<int>> recipients;
    if (!targets) {
        recipients.append(std::nullopt);
    } else {
        for (int s : *targets)
            if (!recipients.contains(std::optional<int>(s)))
                recipients.append(s);
    }
    for (const auto &r : recipients) {
        ChatMessage m;
        m.id = m_nextId++;
        m.text = t;
        m.from = ChatMessage::From::Controller;
        m.target = r;
        m.createdAtMs = m_clock();
        ids.append(m.id);
        m_messages.append(m);
    }
    while (m_messages.size() > kChatMaxMessages)
        m_messages.removeFirst();
    scheduleSave();
    emit changed();
    return ids;
}

bool MessageService::sendFromOperator(int station, const QString &text)
{
    const QString t = normalizeText(text);
    if (t.isEmpty() || !m_comms.contains(station))
        return false;
    ChatMessage m;
    m.id = m_nextId++;
    m.text = t;
    m.from = ChatMessage::From::Operator;
    m.operatorStation = station;
    m.createdAtMs = m_clock();
    append(m);
    return true;
}

bool MessageService::acknowledge(qint64 id, int station)
{
    if (!m_comms.contains(station))
        return false;
    for (auto &m : m_messages) {
        if (m.id != id)
            continue;
        if (m.from != ChatMessage::From::Controller)
            return false;
        if (m.target && *m.target != station)
            return false;
        if (m.ackedBy.contains(station))
            return false;
        m.ackedBy.append(station);
        scheduleSave();
        emit changed();
        return true;
    }
    return false;
}

void MessageService::clear()
{
    m_messages.clear();
    scheduleSave();
    emit changed();
}

QJsonArray MessageService::toJson() const
{
    QJsonArray out;
    for (const auto &m : m_messages)
        out.append(toWire(m));
    return out;
}

void MessageService::append(ChatMessage msg)
{
    m_messages.append(std::move(msg));
    while (m_messages.size() > kChatMaxMessages)
        m_messages.removeFirst();
    scheduleSave();
    emit changed();
}

void MessageService::scheduleSave()
{
    if (!m_path.isEmpty())
        m_saveTimer.start();
}

void MessageService::flush()
{
    m_saveTimer.stop();
    if (m_path.isEmpty())
        return;
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly)) {
        qCWarning(lcChat) << "cannot save chat:" << f.errorString();
        return;
    }
    const QJsonObject root{{"nextId"_L1, m_nextId}, {"messages"_L1, toJson()}};
    f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    if (!f.commit())
        qCWarning(lcChat) << "cannot save chat:" << f.errorString();
}

void MessageService::load()
{
    if (m_path.isEmpty())
        return;
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    for (const auto &v : root.value("messages"_L1).toArray())
        if (auto m = fromWire(v.toObject()))
            m_messages.append(*m);
    while (m_messages.size() > kChatMaxMessages)
        m_messages.removeFirst();
    qint64 maxId = 0;
    for (const auto &m : m_messages)
        maxId = std::max(maxId, m.id);
    m_nextId = std::max(root.value("nextId"_L1).toInteger(1), maxId + 1);
}

} // namespace adv
