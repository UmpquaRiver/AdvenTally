// SPDX-License-Identifier: GPL-3.0-or-later
#include "corehost.h"

#include <QVariantMap>

using namespace Qt::StringLiterals;
using namespace adv;

CoreHost::CoreHost(QObject *parent) : QObject(parent)
{
    m_thread.setObjectName(u"core"_s);
}

CoreHost::~CoreHost()
{
    if (m_context) {
        QMetaObject::invokeMethod(m_context, [this] {
            delete m_core; // stops sources and the gateway, flushes config/chat
            m_core = nullptr;
            delete m_context;
        }, Qt::BlockingQueuedConnection);
    }
    m_thread.quit();
    m_thread.wait();
}

bool CoreHost::start(const Core::Options &options)
{
    m_thread.start();
    m_context = new QObject;
    m_context->moveToThread(&m_thread);

    // Build the core on its own thread so every object it owns lives there.
    bool ok = false;
    QMetaObject::invokeMethod(m_context, [this, options, &ok] {
        m_core = new Core(options);
        QString error;
        ok = m_core->start(&error);
        m_startError = error;
        m_snapshot = m_core->snapshot();
        connect(m_core, &Core::snapshotChanged, this, [this](const CoreSnapshot &snap) {
            // Runs on the GUI thread (queued: this object lives there).
            m_snapshot = snap;
            emit changed();
        }, Qt::QueuedConnection);
    }, Qt::BlockingQueuedConnection);
    emit changed();
    return ok;
}

template <typename F>
void CoreHost::onCore(F &&f)
{
    if (!m_core)
        return;
    QMetaObject::invokeMethod(m_core, std::forward<F>(f), Qt::QueuedConnection);
}

QVariantList CoreHost::stations() const
{
    QVariantList out;
    for (const auto &s : m_snapshot.tally.stations)
        out.append(QVariantMap{
            {u"number"_s, s.number},
            {u"name"_s, s.name},
            {u"state"_s, QString(toWireName(s.state))},
            {u"showOnTally"_s, s.showOnTally},
            {u"commsEnabled"_s, s.commsEnabled},
        });
    return out;
}

QVariantList CoreHost::sources() const
{
    QVariantList out;
    for (const auto &s : m_snapshot.sources)
        out.append(QVariantMap{
            {u"id"_s, s.config.id},
            {u"name"_s, s.config.name},
            {u"type"_s, s.config.type},
            {u"enabled"_s, s.config.enabled},
            {u"host"_s, s.config.params.value(u"host"_s).toString()},
            {u"status"_s, statusName(s.status)},
            {u"detail"_s, s.detail},
            {u"inputCount"_s, s.inputs.size()},
        });
    return out;
}

QVariantList CoreHost::chat() const
{
    QVariantList out;
    for (const auto &m : m_snapshot.chat) {
        QVariantList acked;
        for (int s : m.ackedBy)
            acked.append(s);
        out.append(QVariantMap{
            {u"id"_s, m.id},
            {u"text"_s, m.text},
            {u"fromOperator"_s, m.from == ChatMessage::From::Operator},
            {u"station"_s, m.from == ChatMessage::From::Operator ? m.operatorStation : m.target.value_or(0)},
            {u"ackedBy"_s, acked},
            {u"createdAt"_s, QDateTime::fromMSecsSinceEpoch(m.createdAtMs)},
        });
    }
    return out;
}

QVariantList CoreHost::clients() const
{
    QVariantList out;
    for (const auto &c : m_snapshot.clients)
        out.append(QVariantMap{
            {u"address"_s, c.address},
            {u"v2"_s, c.v2},
            {u"station"_s, c.stationNumber.value_or(0)},
            {u"audioReady"_s, c.audioReady},
            {u"connectedAt"_s, c.connectedAt.toLocalTime()},
        });
    return out;
}

void CoreHost::sendChat(const QVariantList &targets, const QString &text)
{
    QList<int> stations;
    for (const auto &t : targets)
        stations.append(t.toInt());
    onCore([core = m_core, stations, text] {
        if (stations.isEmpty())
            core->sendChatToAll(text);
        else
            core->sendChatTo(stations, text);
    });
}

void CoreHost::clearChat()
{
    onCore([core = m_core] { core->clearChat(); });
}

void CoreHost::setStationFlags(int number, bool showOnTally, bool commsEnabled)
{
    onCore([core = m_core, number, showOnTally, commsEnabled] {
        core->updateStationFlags({{number, showOnTally, commsEnabled}});
    });
}

void CoreHost::setSourceHost(const QString &sourceId, const QString &host)
{
    onCore([core = m_core, sourceId, host = host.trimmed()] {
        QList<SourceConfig> sources = core->config().sources;
        for (auto &s : sources) {
            if (s.id != sourceId)
                continue;
            s.params.insert(u"host"_s, host);
            s.enabled = !host.isEmpty();
        }
        core->setSources(sources);
    });
}

void CoreHost::restartSources()
{
    onCore([core = m_core] { core->restartSources(); });
}
