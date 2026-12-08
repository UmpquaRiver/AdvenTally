// SPDX-License-Identifier: GPL-3.0-or-later
#include "core.h"

#include "comms/messageservice.h"
#include "config/configstore.h"
#include "sources/sourcemanager.h"
#include "sources/sourcetypes.h"
#include "talk/rtcpeers.h"
#include "talk/talkservice.h"

#include <QJsonArray>
#include <QLoggingCategory>
#include <QMetaMethod>
#include <QNetworkInterface>
#include <QSet>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcCore, "adventally.core")

namespace adv {

namespace {

QJsonObject statusMessage(const TallyView &view)
{
    QJsonArray cameras;
    for (const auto &s : view.stations)
        cameras.append(QJsonObject{
            {"input"_L1, s.number},
            {"name"_L1, s.name},
            {"enabled"_L1, s.showOnTally},
            {"operated"_L1, s.commsEnabled},
        });
    return QJsonObject{{"type"_L1, u"status"_s}, {"cameras"_L1, cameras}};
}

QJsonObject tallyMessage(const TallyView &view)
{
    QJsonArray cameras;
    for (const auto &s : view.stations) {
        if (!s.showOnTally)
            continue;
        cameras.append(QJsonObject{
            {"input"_L1, s.number},
            {"name"_L1, s.name},
            {"state"_L1, QString(toWireName(s.state))},
            {"operated"_L1, s.commsEnabled},
        });
    }
    return QJsonObject{{"type"_L1, u"tally"_s}, {"cameras"_L1, cameras}, {"transition"_L1, view.inTransition}};
}

QSet<int> commsStations(const AppConfig &cfg)
{
    QSet<int> out;
    for (const auto &s : cfg.stations)
        if (s.commsEnabled)
            out.insert(s.number);
    return out;
}

} // namespace

QStringList lanIPv4Addresses()
{
    QStringList out;
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)
            || (flags & QNetworkInterface::IsLoopBack))
            continue;
        // Container and VM bridges are not reachable from a phone.
        static const QStringList virtualPrefixes{u"docker"_s, u"br-"_s, u"veth"_s, u"virbr"_s, u"vboxnet"_s,
                                                 u"vmnet"_s, u"lxc"_s, u"lxd"_s, u"podman"_s, u"cni"_s,
                                                 u"vEthernet"_s};
        const QString name = iface.name();
        const QString human = iface.humanReadableName();
        if (std::any_of(virtualPrefixes.begin(), virtualPrefixes.end(), [&](const QString &p) {
                return name.startsWith(p) || human.startsWith(p);
            }))
            continue;
        for (const auto &entry : iface.addressEntries()) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback() && !ip.isLinkLocal())
                out.append(ip.toString());
        }
    }
    out.removeDuplicates();
    return out;
}

Core::Core(Options options, QObject *parent)
    : QObject(parent),
      m_options(std::move(options)),
      m_store(std::make_unique<ConfigStore>(m_options.configPath)),
      m_sources(new SourceManager(this)),
      m_chat(new MessageService(m_options.chatPath, this)),
      m_gateway(new Gateway(this)),
      m_talk(new TalkService(this)),
      m_saveTimer(this),
      m_publishTimer(this)
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500);
    connect(&m_saveTimer, &QTimer::timeout, this, [this] {
        if (!m_store->save(m_config))
            qCWarning(lcCore).noquote() << "could not save" << m_store->path() << ":" << m_store->errorString();
    });
    m_publishTimer.setSingleShot(true);
    m_publishTimer.setInterval(0);
    connect(&m_publishTimer, &QTimer::timeout, this, &Core::publish);

    connect(m_sources, &SourceManager::sourceChanged, this, &Core::onSourceChanged);
    connect(m_sources, &SourceManager::inputsChanged, this, &Core::onInputsChanged);
    connect(m_chat, &MessageService::changed, this, [this] {
        m_gateway->setChat(m_chat->toJson());
        schedulePublish();
    });
    connect(m_gateway, &Gateway::operatorChat, m_chat, &MessageService::sendFromOperator);
    connect(m_gateway, &Gateway::operatorAck, m_chat, &MessageService::acknowledge);
    connect(m_gateway, &Gateway::clientsChanged, this, &Core::onClientsChanged);

    // Push-to-talk: WebRTC signaling rides on the remotes' WebSocket.
    RtcPeers &peers = m_talk->peers();
    connect(m_gateway, &Gateway::rtcRequested, &peers, &RtcPeers::open);
    connect(m_gateway, &Gateway::rtcStopped, &peers, &RtcPeers::close);
    connect(m_gateway, &Gateway::rtcAnswer, &peers, &RtcPeers::setAnswer);
    connect(m_gateway, &Gateway::rtcCandidate, &peers, &RtcPeers::addCandidate);
    connect(&peers, &RtcPeers::offer, this, [this](int id, const QString &sdp) {
        m_gateway->sendToClient(id, QJsonObject{{"type"_L1, u"rtc.offer"_s}, {"sdp"_L1, sdp}});
        if (m_talk->talking())
            sendTalkState();
    });
    connect(m_talk, &TalkService::talkingChanged, this, [this] {
        sendTalkState();
        schedulePublish();
    });
    connect(m_talk, &TalkService::failed, this, &Core::commandFailed);
}

Core::~Core()
{
    if (m_saveTimer.isActive()) {
        m_saveTimer.stop();
        m_store->save(m_config);
    }
}

bool Core::start(QString *error)
{
    auto loaded = m_store->load();
    m_config = loaded.config;
    m_warning = loaded.warning;
    if (loaded.migratedFromV1)
        qCInfo(lcCore).noquote() << "migrated v1 configuration from" << m_store->path();
    if (loaded.migratedFromV1 || loaded.createdDefault || loaded.restoredFromBackup)
        m_saveTimer.start();

    m_chat->setCommsStations(commsStations(m_config));
    m_gateway->setChat(m_chat->toJson());
    m_sources->setSources(m_config.sources);
    publish();

    const quint16 port = m_options.port.value_or(m_config.webPort);
    if (!m_gateway->listen(m_options.listenAddress, port, error))
        return false;
    m_talk->peers().setPort(m_gateway->port());
    return true;
}

CoreSnapshot Core::snapshot() const
{
    CoreSnapshot snap;
    snap.config = m_config;
    snap.tally = computeTally(m_config, m_sources->states());
    for (const auto &src : m_config.sources)
        snap.sources.append(m_sources->states().value(src.id));
    snap.chat = m_chat->messages();
    snap.clients = m_gateway->clients();
    snap.webPort = m_gateway->port();
    for (const auto &ip : lanIPv4Addresses())
        snap.remoteUrls.append(u"http://%1:%2/"_s.arg(ip).arg(snap.webPort));
    snap.warning = m_warning;
    snap.talking = m_talk->talking();
    snap.talkTargets = m_talk->targets();
    return snap;
}

void Core::schedulePublish()
{
    if (!m_publishTimer.isActive())
        m_publishTimer.start();
}

void Core::publish()
{
    const TallyView view = computeTally(m_config, m_sources->states());
    m_gateway->setStatus(statusMessage(view));
    m_gateway->setTally(tallyMessage(view));
    if (isSignalConnected(QMetaMethod::fromSignal(&Core::snapshotChanged)))
        emit snapshotChanged(snapshot());
}

void Core::configChanged()
{
    m_chat->setCommsStations(commsStations(m_config));
    m_saveTimer.start();
    publish();
}

void Core::onSourceChanged(const QString &)
{
    // Tally must reach the remotes immediately, not on the next loop pass.
    const TallyView view = computeTally(m_config, m_sources->states());
    m_gateway->setTally(tallyMessage(view));
    m_gateway->setStatus(statusMessage(view));
    schedulePublish();
}

void Core::onInputsChanged(const QString &id)
{
    const auto inputs = m_sources->states().value(id).inputs;
    if (inputs.isEmpty())
        return;
    bool changed = false;
    if (m_config.lastKnownInputs.value(id) != inputs) {
        m_config.lastKnownInputs.insert(id, inputs);
        changed = true;
    }
    // First-time setup (as in v1): seed one station per input of the first
    // source that reports any.
    if (m_config.stations.isEmpty()) {
        for (const auto &in : inputs) {
            bool ok = false;
            const int n = in.key.toInt(&ok);
            if (!ok || n < kMinStationNumber || n > kMaxStationNumber || m_config.stationByNumber(n))
                continue;
            Station st;
            st.id = QUuid::createUuid();
            st.number = n;
            st.bindings.append({id, in.key});
            m_config.stations.append(st);
        }
        changed = true;
    }
    if (changed)
        configChanged();
}

void Core::sendChatToAll(const QString &text)
{
    m_chat->sendFromController(std::nullopt, text);
}

void Core::sendChatTo(const QList<int> &stations, const QString &text)
{
    if (!stations.isEmpty())
        m_chat->sendFromController(stations, text);
}

void Core::clearChat()
{
    m_chat->clear();
}

void Core::setStations(const QList<Station> &stations)
{
    QList<Station> clean;
    QSet<int> numbers;
    for (Station st : stations) {
        if (st.number < kMinStationNumber || st.number > kMaxStationNumber || numbers.contains(st.number))
            continue;
        if (st.id.isNull())
            st.id = QUuid::createUuid();
        numbers.insert(st.number);
        clean.append(st);
    }
    std::sort(clean.begin(), clean.end(), [](const Station &a, const Station &b) { return a.number < b.number; });
    if (clean == m_config.stations)
        return;
    m_config.stations = clean;
    configChanged();
}

void Core::updateStationFlags(const QList<StationFlags> &flags)
{
    QList<Station> stations = m_config.stations;
    for (const auto &f : flags) {
        if (f.number < kMinStationNumber || f.number > kMaxStationNumber)
            continue;
        auto it = std::find_if(stations.begin(), stations.end(),
                               [&](const Station &s) { return s.number == f.number; });
        if (it == stations.end()) {
            Station st;
            st.number = f.number;
            if (!m_config.sources.isEmpty())
                st.bindings.append({m_config.sources.first().id, QString::number(f.number)});
            stations.append(st);
            it = stations.end() - 1;
        }
        if (f.showOnTally)
            it->showOnTally = *f.showOnTally;
        if (f.commsEnabled)
            it->commsEnabled = *f.commsEnabled;
    }
    setStations(stations);
}

void Core::upsertStation(const Station &station)
{
    if (station.number < kMinStationNumber || station.number > kMaxStationNumber) {
        emit commandFailed(tr("Station numbers run from %1 to %2.").arg(kMinStationNumber).arg(kMaxStationNumber));
        return;
    }
    const Station *clash = m_config.stationByNumber(station.number);
    if (clash && (station.id.isNull() || clash->id != station.id)) {
        emit commandFailed(tr("Station %1 already exists.").arg(station.number));
        return;
    }
    Station st = station;
    st.name = st.name.trimmed();
    QList<Station> stations = m_config.stations;
    auto it = st.id.isNull() ? stations.end()
                             : std::find_if(stations.begin(), stations.end(),
                                            [&](const Station &s) { return s.id == st.id; });
    if (it == stations.end()) {
        if (st.id.isNull())
            st.id = QUuid::createUuid();
        stations.append(st);
    } else {
        *it = st;
    }
    setStations(stations);
}

void Core::removeStation(const QUuid &id)
{
    QList<Station> stations = m_config.stations;
    stations.removeIf([&](const Station &s) { return s.id == id; });
    setStations(stations);
}

void Core::setSources(const QList<SourceConfig> &sources)
{
    if (sources == m_config.sources)
        return;
    QSet<QString> ids;
    for (const auto &s : sources)
        ids.insert(s.id);
    // Forget what belonged to removed sources.
    for (auto &st : m_config.stations)
        st.bindings.removeIf([&](const Binding &b) { return !ids.contains(b.sourceId); });
    for (auto it = m_config.lastKnownInputs.begin(); it != m_config.lastKnownInputs.end();)
        it = ids.contains(it.key()) ? std::next(it) : m_config.lastKnownInputs.erase(it);
    m_config.sources = sources;
    m_sources->setSources(sources);
    configChanged();
}

void Core::upsertSource(SourceConfig source)
{
    source.name = source.name.trimmed();
    if (!sourceType(source.type)) {
        emit commandFailed(tr("Unknown switcher type “%1”.").arg(source.type));
        return;
    }
    source.params = normalizedParams(source.type, source.params);
    QList<SourceConfig> sources = m_config.sources;
    auto it = std::find_if(sources.begin(), sources.end(), [&](const SourceConfig &s) { return s.id == source.id; });
    if (source.id.isEmpty() || it == sources.end()) {
        int n = 1;
        while (m_config.sourceById(u"%1-%2"_s.arg(source.type).arg(n)))
            ++n;
        if (source.id.isEmpty())
            source.id = u"%1-%2"_s.arg(source.type).arg(n);
        if (source.name.isEmpty())
            source.name = source.id;
        sources.append(source);
    } else {
        if (source.name.isEmpty())
            source.name = it->name;
        *it = source;
    }
    setSources(sources);
}

void Core::removeSource(const QString &id)
{
    QList<SourceConfig> sources = m_config.sources;
    sources.removeIf([&](const SourceConfig &s) { return s.id == id; });
    setSources(sources);
}

void Core::setWebPort(quint16 port)
{
    if (port == 0) {
        emit commandFailed(tr("Choose a port from 1 to 65535."));
        return;
    }
    if (port == m_gateway->port() && port == m_config.webPort)
        return;
    if (port != m_gateway->port()) {
        QString error;
        if (!m_gateway->listen(m_options.listenAddress, port, &error)) {
            emit commandFailed(error);
            return;
        }
        qCInfo(lcCore) << "web remote now on port" << port;
        m_talk->peers().setPort(m_gateway->port());
    }
    m_config.webPort = port;
    configChanged();
}

void Core::onClientsChanged()
{
    QList<TalkService::Listener> listeners;
    QSet<int> present;
    for (const auto &c : m_gateway->clients()) {
        present.insert(c.connectionId);
        listeners.append({c.connectionId, c.stationNumber});
    }
    for (const int id : m_talk->peers().ids()) {
        if (!present.contains(id))
            m_talk->peers().close(id);
    }
    m_talk->setListeners(listeners);
    if (m_talk->talking())
        sendTalkState(); // a remote may have changed station
    schedulePublish();
}

void Core::setTalking(bool on, const QList<int> &stations)
{
    m_talk->setTalking(on, stations);
    if (on)
        sendTalkState(); // the targets may have changed while talking
}

void Core::setTalkInput(const QString &deviceName)
{
    m_talk->setInputDevice(deviceName);
}

void Core::sendTalkState()
{
    const bool on = m_talk->talking();
    for (const auto &c : m_gateway->clients()) {
        if (!c.v2)
            continue;
        m_gateway->sendToClient(c.connectionId, QJsonObject{
            {"type"_L1, u"talk.state"_s},
            {"active"_L1, on},
            {"toMe"_L1, on && m_talk->reaches(c.stationNumber)}});
    }
}

void Core::assignClientStation(int connectionId, std::optional<int> station)
{
    if (!m_gateway->assignStation(connectionId, station))
        emit commandFailed(tr("That remote is too old to be assigned a station. Reload it in the browser."));
}

void Core::disconnectClient(int connectionId)
{
    m_gateway->disconnectClient(connectionId);
}

void Core::stopSources()
{
    m_sources->stopAll();
}

void Core::restartSource(const QString &id)
{
    m_sources->restart(id);
}

} // namespace adv
