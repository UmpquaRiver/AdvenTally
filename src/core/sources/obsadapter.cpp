// SPDX-License-Identifier: GPL-3.0-or-later
#include "sources/obsadapter.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QUrl>
#include <QWebSocket>

using namespace Qt::StringLiterals;

namespace adv {

namespace {

enum Op { Hello = 0, Identify = 1, Identified = 2, Event = 5, Request = 6, RequestResponse = 7 };

// General | Scenes | Inputs | Transitions | SceneItems | Ui
constexpr int kEventSubscriptions = (1 << 0) | (1 << 2) | (1 << 3) | (1 << 4) | (1 << 7) | (1 << 10);
constexpr int kAuthenticationFailed = 4009;

QList<obs::SceneItem> itemsFrom(const QJsonArray &array)
{
    QList<obs::SceneItem> out;
    for (const auto &v : array) {
        const auto o = v.toObject();
        obs::SceneItem item;
        item.id = o.value("sceneItemId"_L1).toInt();
        item.sourceName = o.value("sourceName"_L1).toString();
        item.enabled = o.value("sceneItemEnabled"_L1).toBool(true);
        item.isGroup = o.value("isGroup"_L1).toBool();
        item.isScene = !item.isGroup && o.value("sourceType"_L1).toString() == "OBS_SOURCE_TYPE_SCENE"_L1;
        if (!item.sourceName.isEmpty())
            out.append(item);
    }
    return out;
}

} // namespace

ObsAdapter::ObsAdapter(QObject *parent)
    : SourceAdapter(parent), m_tick(this), m_retry(this), m_refreshSoon(this), m_fadeDone(this)
{
    connect(&m_tick, &QTimer::timeout, this, [this] {
        if (!m_socket)
            return;
        if (m_lastHeard.elapsed() > m_timing.deadAfterMs) {
            dropConnection(SourceStatus::Connecting,
                           m_socket->state() == QAbstractSocket::ConnectedState
                               ? u"OBS stopped responding"_s
                               : u"No answer from %1:%2"_s.arg(m_host).arg(m_port), Retry::Backoff);
            return;
        }
        if (m_socket->state() == QAbstractSocket::ConnectedState)
            m_socket->ping();
    });
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &ObsAdapter::connectNow);
    m_refreshSoon.setSingleShot(true);
    connect(&m_refreshSoon, &QTimer::timeout, this, &ObsAdapter::refresh);
    m_fadeDone.setSingleShot(true);
    connect(&m_fadeDone, &QTimer::timeout, this, [this] {
        // Safety net in case the transition-ended event never comes.
        m_model.fadingOut.clear();
        m_model.transitioning = false;
        publish();
    });
}

ObsAdapter::~ObsAdapter() = default;

void ObsAdapter::doStart(const QVariantMap &params)
{
    m_running = false;
    dropConnection(SourceStatus::Disabled, QString(), Retry::No);
    m_backoff.reset();
    m_host = params.value(u"host"_s).toString().trimmed();
    const int port = params.value(u"port"_s, int(obs::kDefaultPort)).toInt();
    m_port = (port > 0 && port < 65536) ? static_cast<quint16>(port) : obs::kDefaultPort;
    m_password = params.value(u"password"_s).toString();
    m_lastInputs.clear();
    m_tallySent = false;
    if (m_host.isEmpty()) {
        emit statusChanged(SourceStatus::Failed, u"No OBS address set"_s);
        return;
    }
    m_running = true;
    connectNow();
}

void ObsAdapter::doStop()
{
    m_running = false;
    dropConnection(SourceStatus::Disabled, QString(), Retry::No);
    emit statusChanged(SourceStatus::Disabled, QString());
}

void ObsAdapter::connectNow()
{
    if (!m_running)
        return;
    dropConnection(SourceStatus::Connecting, QString(), Retry::No);
    emit statusChanged(SourceStatus::Connecting, u"Connecting to %1:%2"_s.arg(m_host).arg(m_port));
    m_socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    connect(m_socket, &QWebSocket::textMessageReceived, this, &ObsAdapter::onMessage);
    connect(m_socket, &QWebSocket::pong, this, [this] { m_lastHeard.start(); });
    connect(m_socket, &QWebSocket::disconnected, this, [this] {
        if (!m_socket)
            return;
        // 4009 is outside Qt's CloseCode enum: compare as a number, and
        // accept OBS's reason text too.
        if (static_cast<int>(m_socket->closeCode()) == kAuthenticationFailed
            || m_socket->closeReason().contains(u"Authentication"_s, Qt::CaseInsensitive))
            dropConnection(SourceStatus::Failed, u"OBS rejected the password"_s, Retry::Slowly);
        else
            dropConnection(SourceStatus::Connecting,
                           m_ready ? u"OBS closed the connection"_s : u"Cannot reach OBS at %1:%2"_s.arg(m_host).arg(m_port), Retry::Backoff);
    });
    m_lastHeard.start();
    m_tick.start(m_timing.pingMs);
    QUrl url;
    url.setScheme(u"ws"_s);
    url.setHost(m_host);
    url.setPort(m_port);
    m_socket->open(url);
}

void ObsAdapter::dropConnection(SourceStatus status, const QString &why, Retry retry)
{
    m_tick.stop();
    m_refreshSoon.stop();
    m_fadeDone.stop();
    if (m_socket) {
        QWebSocket *s = m_socket;
        m_socket = nullptr;
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }
    m_pending.clear();
    m_outstanding = 0;
    ++m_generation;
    m_ready = false;
    m_tallySent = false;
    m_model = {};
    if (m_running && !why.isEmpty()) {
        emit statusChanged(status, why);
        // A wrong password retries at its own pace; everything else backs off.
        if (retry == Retry::Slowly)
            m_retry.start(m_timing.authRetryMs);
        else if (retry == Retry::Backoff)
            m_retry.start(m_backoff.next());
    }
}

void ObsAdapter::onMessage(const QString &text)
{
    m_lastHeard.start();
    const auto doc = QJsonDocument::fromJson(text.toUtf8());
    if (!doc.isObject())
        return;
    const auto msg = doc.object();
    const int op = msg.value("op"_L1).toInt(-1);
    const auto d = msg.value("d"_L1).toObject();
    switch (op) {
    case Hello:
        onHello(d);
        break;
    case Identified:
        refresh();
        break;
    case Event:
        onEvent(d.value("eventType"_L1).toString(), d.value("eventData"_L1).toObject());
        break;
    case RequestResponse: {
        const auto handler = m_pending.take(d.value("requestId"_L1).toString());
        if (handler) {
            const bool ok = d.value("requestStatus"_L1).toObject().value("result"_L1).toBool();
            handler(ok, d.value("responseData"_L1).toObject());
        }
        break;
    }
    default:
        break;
    }
}

void ObsAdapter::onHello(const QJsonObject &d)
{
    m_obsVersion = d.value("obsWebSocketVersion"_L1).toString();
    QJsonObject identify{{u"rpcVersion"_s, 1}, {u"eventSubscriptions"_s, kEventSubscriptions}};
    const auto auth = d.value("authentication"_L1).toObject();
    if (!auth.isEmpty()) {
        if (m_password.isEmpty()) {
            dropConnection(SourceStatus::Failed, u"OBS needs a password: set it in the switcher settings"_s, Retry::Slowly);
            return;
        }
        identify.insert(u"authentication"_s,
                        obs::authResponse(m_password, auth.value("salt"_L1).toString(),
                                          auth.value("challenge"_L1).toString()));
    }
    const QJsonObject msg{{u"op"_s, Identify}, {u"d"_s, identify}};
    m_socket->sendTextMessage(QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact)));
}

void ObsAdapter::request(const QString &type, const QJsonObject &data, Handler handler)
{
    if (!m_socket)
        return;
    const QString id = QString::number(++m_nextRequest);
    m_pending.insert(id, std::move(handler));
    QJsonObject d{{u"requestType"_s, type}, {u"requestId"_s, id}};
    if (!data.isEmpty())
        d.insert(u"requestData"_s, data);
    const QJsonObject msg{{u"op"_s, Request}, {u"d"_s, d}};
    m_socket->sendTextMessage(QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact)));
}

void ObsAdapter::refresh()
{
    const int generation = ++m_generation;
    m_building = {};
    m_requested.clear();
    m_outstanding = 2;
    request(u"GetCurrentSceneTransition"_s, {}, [this, generation](bool ok, const QJsonObject &data) {
        if (generation != m_generation)
            return;
        if (ok)
            m_transitionMs = data.value("transitionDuration"_L1).toInt(0);
        finishFetch(generation);
    });
    request(u"GetSceneList"_s, {}, [this, generation](bool ok, const QJsonObject &data) {
        if (generation != m_generation)
            return;
        if (ok) {
            auto scenes = data.value("scenes"_L1).toArray().toVariantList();
            // OBS lists scenes bottom-up by sceneIndex; show them as its UI does.
            std::sort(scenes.begin(), scenes.end(), [](const QVariant &a, const QVariant &b) {
                return a.toMap().value(u"sceneIndex"_s).toInt() > b.toMap().value(u"sceneIndex"_s).toInt();
            });
            for (const auto &s : std::as_const(scenes))
                m_building.scenes.append(s.toMap().value(u"sceneName"_s).toString());
            m_building.program = data.value("currentProgramSceneName"_L1).toString();
            m_building.preview = data.value("currentPreviewSceneName"_L1).toString();
            for (const auto &scene : std::as_const(m_building.scenes))
                fetchItems(generation, scene, false);
        }
        finishFetch(generation);
    });
}

void ObsAdapter::fetchItems(int generation, const QString &name, bool group)
{
    // A group may also be listed as a scene; then both requests are made.
    const QString tag = (group ? u"g:"_s : u"s:"_s) + name;
    if (m_requested.contains(tag))
        return;
    m_requested.insert(tag);
    ++m_outstanding;
    request(group ? u"GetGroupSceneItemList"_s : u"GetSceneItemList"_s, {{u"sceneName"_s, name}},
            [this, generation, name](bool ok, const QJsonObject &data) {
                if (generation != m_generation)
                    return;
                if (ok) {
                    const auto items = itemsFrom(data.value("sceneItems"_L1).toArray());
                    if (!items.isEmpty() || !m_building.items.contains(name))
                        m_building.items.insert(name, items);
                    for (const auto &item : items)
                        if (item.isGroup)
                            fetchItems(generation, item.sourceName, true);
                }
                finishFetch(generation);
            });
}

void ObsAdapter::finishFetch(int generation)
{
    if (generation != m_generation || --m_outstanding > 0)
        return;
    // Keep a transition that is already running.
    m_building.fadingOut = m_model.fadingOut;
    m_building.transitioning = m_model.transitioning;
    m_model = std::move(m_building);
    m_building = {};
    const bool first = !m_ready;
    m_ready = true;
    m_backoff.reset();
    publish();
    if (first)
        emit statusChanged(SourceStatus::Connected,
                           m_obsVersion.isEmpty() ? u"OBS"_s : u"OBS (obs-websocket %1)"_s.arg(m_obsVersion));
}

void ObsAdapter::transitionStarted()
{
    m_model.transitioning = true;
    m_fadeDone.start(std::max(0, m_transitionMs) + 1000);
}

void ObsAdapter::onEvent(const QString &type, const QJsonObject &data)
{
    if (type == "CurrentProgramSceneChanged"_L1) {
        const QString scene = data.value("sceneName"_L1).toString();
        if (scene != m_model.program) {
            m_model.fadingOut = m_model.program;
            m_model.program = scene;
            transitionStarted();
        }
        m_building.program = scene;
        publish();
    } else if (type == "CurrentPreviewSceneChanged"_L1) {
        m_model.preview = m_building.preview = data.value("sceneName"_L1).toString();
        publish();
    } else if (type == "SceneTransitionStarted"_L1) {
        transitionStarted();
        publish();
    } else if (type == "SceneTransitionEnded"_L1 || type == "SceneTransitionVideoEnded"_L1) {
        m_fadeDone.stop();
        m_model.fadingOut.clear();
        m_model.transitioning = false;
        publish();
    } else if (type == "SceneItemEnableStateChanged"_L1) {
        const auto it = m_model.items.find(data.value("sceneName"_L1).toString());
        if (it != m_model.items.end()) {
            const int id = data.value("sceneItemId"_L1).toInt();
            for (auto &item : *it)
                if (item.id == id)
                    item.enabled = data.value("sceneItemEnabled"_L1).toBool();
        }
        publish();
    } else if (type == "StudioModeStateChanged"_L1) {
        if (!data.value("studioModeEnabled"_L1).toBool()) {
            m_model.preview.clear();
            publish();
        } else {
            m_refreshSoon.start(m_timing.refreshDebounceMs);
        }
    } else if (type == "CurrentSceneTransitionChanged"_L1 || type == "CurrentSceneTransitionDurationChanged"_L1) {
        if (data.contains("transitionDuration"_L1))
            m_transitionMs = data.value("transitionDuration"_L1).toInt();
        else
            m_refreshSoon.start(m_timing.refreshDebounceMs);
    } else if (type == "ExitStarted"_L1) {
        dropConnection(SourceStatus::Connecting, u"OBS is shutting down"_s, Retry::Backoff);
    } else if (type == "SceneCreated"_L1 || type == "SceneRemoved"_L1 || type == "SceneNameChanged"_L1
               || type == "SceneListChanged"_L1 || type == "SceneItemCreated"_L1 || type == "SceneItemRemoved"_L1
               || type == "SceneItemListReindexed"_L1 || type == "InputNameChanged"_L1
               || type == "InputCreated"_L1 || type == "InputRemoved"_L1) {
        // Scenes or their contents changed: fetch everything again, once.
        m_refreshSoon.start(m_timing.refreshDebounceMs);
    }
}

void ObsAdapter::publish()
{
    if (!m_ready)
        return;
    const auto inputs = obs::inputsFor(m_model);
    if (inputs != m_lastInputs || !m_tallySent) {
        m_lastInputs = inputs;
        emit inputsChanged(inputs);
    }
    const auto tally = obs::tallyFor(m_model);
    if (!m_tallySent || tally != m_lastTally) {
        m_lastTally = tally;
        m_tallySent = true;
        emit tallyChanged(tally);
    }
}

} // namespace adv
