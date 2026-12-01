// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "domain/chat.h"

#include <QJsonArray>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <functional>

namespace adv {

/**
 * Group chat between the admin and station operators, with targeted
 * messages and acknowledgements. Keeps the newest kChatMaxMessages and
 * persists them (atomically, debounced) so a restart loses nothing.
 */
class MessageService : public QObject {
    Q_OBJECT

public:
    using Clock = std::function<qint64()>; ///< epoch ms; injectable for tests

    /** @param storagePath chat.json path; empty = memory only. */
    explicit MessageService(QString storagePath = {}, QObject *parent = nullptr);
    ~MessageService() override;

    void setClock(Clock clock) { m_clock = std::move(clock); }
    /** Stations allowed to send and acknowledge (v1 "operated"). */
    void setCommsStations(const QSet<int> &stations) { m_comms = stations; }

    /**
     * Admin message. nullopt targets = everyone; otherwise one message per
     * distinct target station. @return ids created (empty if text is blank).
     */
    QList<qint64> sendFromController(const std::optional<QList<int>> &targets, const QString &text);
    /** Operator message; ignored unless the station has comms enabled. */
    bool sendFromOperator(int station, const QString &text);
    /** Acknowledge a controller message; see docs/protocol-v1.md for the rules. */
    bool acknowledge(qint64 id, int station);
    void clear();

    [[nodiscard]] const QList<ChatMessage> &messages() const { return m_messages; }
    /** Messages in v1 wire format, oldest first. */
    [[nodiscard]] QJsonArray toJson() const;

    /** Write pending changes now (also done automatically). */
    void flush();

    /** Trim and cap text the way v1 did; never splits a surrogate pair. */
    [[nodiscard]] static QString normalizeText(const QString &text);

signals:
    void changed();

private:
    void append(ChatMessage msg);
    void scheduleSave();
    void load();

    QString m_path;
    QList<ChatMessage> m_messages;
    qint64 m_nextId = 1;
    QSet<int> m_comms;
    Clock m_clock;
    QTimer m_saveTimer;
};

} // namespace adv
