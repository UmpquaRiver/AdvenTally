// SPDX-License-Identifier: GPL-3.0-or-later
#include "core.h"

#include "comms/messageservice.h"
#include "config/configstore.h"
#include "sources/sourcemanager.h"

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
    connect(m_gateway, &Gateway::clientsChanged, this, &Core::schedulePublish);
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
    return m_gateway->listen(m_options.listenAddress, port, error);
}

CoreSnapshot Core::snapshot() const
{
    CoreSnapshot snap;
    snap.tally = computeTally(m_config, m_sources->states());
    for (const auto &src : m_config.sources)
        snap.sources.append(m_sources->states().value(src.id));
    snap.chat = m_chat->messages();
    snap.clients = m_gateway->clients();
    snap.webPort = m_gateway->port();
    for (const auto &ip : lanIPv4Addresses())
        snap.remoteUrls.append(u"http://%1:%2/"_s.arg(ip).arg(snap.webPort));
    snap.warning = m_warning;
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

void Core::setSources(const QList<SourceConfig> &sources)
{
    if (sources == m_config.sources)
        return;
    m_config.sources = sources;
    m_sources->setSources(sources);
    configChanged();
}

void Core::stopSources()
{
    m_sources->stopAll();
}

void Core::restartSources()
{
    m_sources->restartAll();
}

} // namespace adv
