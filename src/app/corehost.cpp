// SPDX-License-Identifier: GPL-3.0-or-later
#include "corehost.h"

#include "sources/sourcetypes.h"
#include "talk/audiocapture.h"
#include "talk/talkservice.h"

#include <QSet>

#include <algorithm>
#include <QVariantMap>

using namespace Qt::StringLiterals;
using namespace adv;

namespace {

QString typeName(const QString &type)
{
    const SourceTypeInfo *info = sourceType(type);
    return info ? info->name : type;
}

QVariantList intList(const QList<int> &values)
{
    QVariantList out;
    for (int v : values)
        out.append(v);
    return out;
}

} // namespace

CoreHost::CoreHost(QObject *parent)
    : QObject(parent),
      m_stations("uid", {"number", "name", "customName", "tally", "showOnTally", "commsEnabled",
                        "bindings", "bindingText", "devices", "audioDevices", "unacked"}),
      m_sources("sourceId", {"type", "typeName", "name", "isEnabled", "summary", "params", "status", "detail",
                       "inputCount"}),
      m_chat("messageId", {"text", "fromOperator", "station", "stationName", "toAll", "ackedBy", "waitingFor",
                    "createdAt"})
{
    m_thread.setObjectName(u"core"_s);
    for (RowModel *m : {&m_stations, &m_sources, &m_chat})
        QQmlEngine::setObjectOwnership(m, QQmlEngine::CppOwnership);

    // The talk level meter: polled from the encoder's atomics, no core round trip.
    m_levelTimer.setInterval(50);
    connect(&m_levelTimer, &QTimer::timeout, this, [this] {
        const qreal peak = m_core ? m_core->talk().takeLevel() : 0.0;
        const qreal next = std::max(peak, m_talkLevel * 0.75);
        m_talkLevel = next < 0.01 ? 0.0 : next;
        emit talkLevelChanged();
        if (!m_talking && m_talkLevel == 0.0)
            m_levelTimer.stop();
    });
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
    CoreSnapshot first;
    QMetaObject::invokeMethod(m_context, [this, options, &ok, &first] {
        m_core = new Core(options);
        QString error;
        ok = m_core->start(&error);
        m_startError = error;
        first = m_core->snapshot();
        // Both run on the GUI thread (queued: this object lives there).
        connect(m_core, &Core::snapshotChanged, this, &CoreHost::apply, Qt::QueuedConnection);
        connect(m_core, &Core::commandFailed, this, &CoreHost::notice, Qt::QueuedConnection);
    }, Qt::BlockingQueuedConnection);
    apply(first);
    return ok;
}

template <typename F>
void CoreHost::onCore(F &&f)
{
    if (!m_core)
        return;
    QMetaObject::invokeMethod(m_core, std::forward<F>(f), Qt::QueuedConnection);
}

QString CoreHost::stationLabel(int number) const
{
    for (const auto &s : m_snapshot.tally.stations)
        if (s.number == number)
            return s.name;
    return tr("Camera %1").arg(number);
}

int CoreHost::connectedSources() const
{
    int n = 0;
    for (const auto &s : m_snapshot.sources)
        n += s.status == SourceStatus::Connected ? 1 : 0;
    return n;
}

void CoreHost::apply(const CoreSnapshot &snap)
{
    m_snapshot = snap;
    const AppConfig &cfg = snap.config;

    // ---- Chat (first: stations show unacked counts) ----
    QSet<int> comms;
    for (const auto &s : cfg.stations)
        if (s.commsEnabled)
            comms.insert(s.number);
    QHash<int, int> unacked;
    m_unackedTotal = 0;
    QList<QVariantMap> chatRows;
    for (const auto &m : snap.chat) {
        const bool fromOperator = m.from == ChatMessage::From::Operator;
        QList<int> waiting;
        if (!fromOperator) {
            QList<int> expected = m.target ? QList<int>{*m.target} : comms.values();
            std::sort(expected.begin(), expected.end());
            for (int s : expected)
                if (comms.contains(s) && !m.ackedBy.contains(s))
                    waiting.append(s);
            for (int s : waiting)
                ++unacked[s];
            m_unackedTotal += waiting.isEmpty() ? 0 : 1;
        }
        const int station = fromOperator ? m.operatorStation : m.target.value_or(0);
        chatRows.append({
            {u"messageId"_s, m.id},
            {u"text"_s, m.text},
            {u"fromOperator"_s, fromOperator},
            {u"station"_s, station},
            {u"stationName"_s, station ? stationLabel(station) : tr("Everyone")},
            {u"toAll"_s, !fromOperator && !m.target},
            {u"ackedBy"_s, intList(m.ackedBy)},
            {u"waitingFor"_s, intList(waiting)},
            {u"createdAt"_s, QDateTime::fromMSecsSinceEpoch(m.createdAtMs)},
        });
    }

    // ---- Stations ----
    QHash<int, int> devices;
    QHash<int, int> audio;
    for (const auto &c : snap.clients) {
        if (!c.stationNumber)
            continue;
        ++devices[*c.stationNumber];
        if (c.audioReady)
            ++audio[*c.stationNumber];
    }
    QHash<QString, QString> sourceNames;
    for (const auto &s : cfg.sources)
        sourceNames.insert(s.id, s.name.isEmpty() ? s.id : s.name);
    auto inputName = [&](const Binding &b) {
        for (const auto &in : inputsOf(b.sourceId))
            if (in.toMap().value(u"key"_s).toString() == b.inputKey)
                return in.toMap().value(u"name"_s).toString();
        return b.inputKey;
    };
    QList<QVariantMap> stationRows;
    for (const auto &view : snap.tally.stations) {
        const Station *st = cfg.stationByNumber(view.number);
        if (!st)
            continue;
        QVariantList bindings;
        QStringList bindingText;
        for (const auto &b : st->bindings) {
            bindings.append(QVariantMap{{u"source"_s, b.sourceId}, {u"input"_s, b.inputKey}});
            bindingText.append(u"%1 › %2"_s.arg(sourceNames.value(b.sourceId, b.sourceId), inputName(b)));
        }
        stationRows.append({
            {u"uid"_s, st->id.toString(QUuid::WithoutBraces)},
            {u"number"_s, view.number},
            {u"name"_s, view.name},
            {u"customName"_s, st->name},
            {u"tally"_s, QString(toWireName(view.state))},
            {u"showOnTally"_s, view.showOnTally},
            {u"commsEnabled"_s, view.commsEnabled},
            {u"bindings"_s, bindings},
            {u"bindingText"_s, bindingText.isEmpty() ? tr("Not bound") : bindingText.join(u", "_s)},
            {u"devices"_s, devices.value(view.number)},
            {u"audioDevices"_s, audio.value(view.number)},
            {u"unacked"_s, unacked.value(view.number)},
        });
    }

    // ---- Sources ----
    QList<QVariantMap> sourceRows;
    for (const auto &s : snap.sources) {
        sourceRows.append({
            {u"sourceId"_s, s.config.id},
            {u"type"_s, s.config.type},
            {u"typeName"_s, typeName(s.config.type)},
            {u"name"_s, s.config.name},
            {u"isEnabled"_s, s.config.enabled},
            {u"summary"_s, sourceSummary(s.config)},
            {u"params"_s, normalizedParams(s.config.type, s.config.params)},
            {u"status"_s, statusName(s.status)},
            {u"detail"_s, s.detail},
            {u"inputCount"_s, s.inputs.size()},
        });
    }

    m_chat.setRows(std::move(chatRows));
    m_stations.setRows(std::move(stationRows));
    m_sources.setRows(std::move(sourceRows));
    emit changed();
}

// ---- Comms -------------------------------------------------------------------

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

// ---- Stations ----------------------------------------------------------------

void CoreHost::saveStation(const QVariantMap &map)
{
    Station st;
    st.id = QUuid::fromString(map.value(u"uid"_s).toString());
    st.number = map.value(u"number"_s).toInt();
    st.name = map.value(u"name"_s).toString();
    st.showOnTally = map.value(u"showOnTally"_s, true).toBool();
    st.commsEnabled = map.value(u"commsEnabled"_s, true).toBool();
    for (const auto &b : map.value(u"bindings"_s).toList()) {
        const QVariantMap bm = b.toMap();
        Binding binding{bm.value(u"source"_s).toString(), bm.value(u"input"_s).toString()};
        if (!binding.sourceId.isEmpty() && !binding.inputKey.isEmpty() && !st.bindings.contains(binding))
            st.bindings.append(binding);
    }
    onCore([core = m_core, st] { core->upsertStation(st); });
}

void CoreHost::removeStation(const QString &id)
{
    onCore([core = m_core, id = QUuid::fromString(id)] { core->removeStation(id); });
}

void CoreHost::setStationFlags(int number, bool showOnTally, bool commsEnabled)
{
    onCore([core = m_core, number, showOnTally, commsEnabled] {
        core->updateStationFlags({{number, showOnTally, commsEnabled}});
    });
}

int CoreHost::nextStationNumber() const
{
    for (int n = kMinStationNumber; n <= kMaxStationNumber; ++n)
        if (!m_snapshot.config.stationByNumber(n))
            return n;
    return 0;
}

QVariantList CoreHost::inputsOf(const QString &sourceId) const
{
    QList<SourceInput> inputs;
    for (const auto &s : m_snapshot.sources)
        if (s.config.id == sourceId)
            inputs = s.inputs;
    if (inputs.isEmpty())
        inputs = m_snapshot.config.lastKnownInputs.value(sourceId);
    QVariantList out;
    for (const auto &in : inputs) {
        const QString name = in.longName.isEmpty() ? in.key : in.longName;
        out.append(QVariantMap{{u"key"_s, in.key}, {u"name"_s, name}});
    }
    return out;
}

// ---- Sources -----------------------------------------------------------------

QVariantList CoreHost::sourceTypes() const
{
    QVariantList out;
    for (const auto &t : adv::sourceTypes()) {
        QVariantList params;
        for (const auto &p : t.params) {
            QVariantList choices;
            for (const auto &c : p.choices)
                choices.append(QVariantMap{{u"value"_s, c.value}, {u"label"_s, c.label}});
            params.append(QVariantMap{
                {u"key"_s, p.key},
                {u"label"_s, p.label},
                {u"kind"_s, paramKindName(p.kind)},
                {u"defaultValue"_s, p.defaultValue},
                {u"min"_s, p.min},
                {u"max"_s, p.max},
                {u"choices"_s, choices},
                {u"placeholder"_s, p.placeholder},
                {u"showIfKey"_s, p.showIfKey},
                {u"showIfValue"_s, p.showIfValue},
            });
        }
        out.append(QVariantMap{
            {u"type"_s, t.type},
            {u"name"_s, t.name},
            {u"params"_s, params},
        });
    }
    return out;
}

void CoreHost::saveSource(const QVariantMap &map)
{
    SourceConfig src;
    src.id = map.value(u"sourceId"_s).toString();
    src.type = map.value(u"type"_s).toString();
    src.name = map.value(u"name"_s).toString();
    src.enabled = map.value(u"isEnabled"_s, true).toBool();
    // Keep params the dialog does not edit (e.g. a custom ATEM port).
    if (const SourceConfig *old = m_snapshot.config.sourceById(src.id); old && old->type == src.type)
        src.params = old->params;
    const QVariantMap edited = map.value(u"params"_s).toMap();
    for (auto it = edited.begin(); it != edited.end(); ++it)
        src.params.insert(it.key(), it.value());
    onCore([core = m_core, src] { core->upsertSource(src); });
}

void CoreHost::removeSource(const QString &id)
{
    onCore([core = m_core, id] { core->removeSource(id); });
}

void CoreHost::restartSource(const QString &id)
{
    onCore([core = m_core, id] { core->restartSource(id); });
}

// ---- Settings ------------------------------------------------------------------

void CoreHost::setTalking(bool on, const QVariantList &targets)
{
    QList<int> stations;
    for (const auto &t : targets)
        stations.append(t.toInt());
    if (on != m_talking) {
        m_talking = on;
        emit talkingChanged();
    }
    if (on)
        m_levelTimer.start();
    onCore([core = m_core, on, stations] { core->setTalking(on, stations); });
}

QStringList CoreHost::inputDevices() const
{
    QStringList names;
    for (const auto &d : AudioCapture::inputDevices())
        names.append(d.name);
    return names;
}

void CoreHost::setTalkInput(const QString &name)
{
    onCore([core = m_core, name] { core->setTalkInput(name); });
}

void CoreHost::setWebPort(int port)
{
    if (port < 1 || port > 65535) {
        emit notice(tr("Choose a port from 1 to 65535."));
        return;
    }
    onCore([core = m_core, port = static_cast<quint16>(port)] { core->setWebPort(port); });
}

