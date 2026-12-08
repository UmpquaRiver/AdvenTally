// SPDX-License-Identifier: GPL-3.0-or-later
#include "net/gateway.h"

#include <QAbstractHttpServer>
#include <QFile>
#include <QFileInfo>
#include <QHttpHeaders>
#include <QHttpServerRequest>
#include <QHttpServerResponder>
#include <QHttpServerWebSocketUpgradeResponse>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QTcpServer>
#include <QWebSocket>

#include <cmath>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcGateway, "adventally.gateway")

namespace adv {

/* ------------------------------------------------------------------------ *
 * Static files: the web remote, embedded as Qt resources under :/web.
 * ------------------------------------------------------------------------ */

class WebServer final : public QAbstractHttpServer {
public:
    explicit WebServer(QObject *parent = nullptr) : QAbstractHttpServer(parent)
    {
        // The remote connects to ws://<host>/ ; nothing else upgrades.
        addWebSocketUpgradeVerifier(this, [](const QHttpServerRequest &request) {
            return request.url().path() == "/"_L1 ? QHttpServerWebSocketUpgradeResponse::accept()
                                                  : QHttpServerWebSocketUpgradeResponse::deny();
        });
    }

    static QByteArray mimeType(const QString &path)
    {
        const QString ext = QFileInfo(path).suffix().toLower();
        if (ext == "html"_L1) return "text/html; charset=utf-8"_ba;
        if (ext == "js"_L1) return "text/javascript; charset=utf-8"_ba;
        if (ext == "css"_L1) return "text/css; charset=utf-8"_ba;
        if (ext == "webmanifest"_L1) return "application/manifest+json"_ba;
        if (ext == "json"_L1) return "application/json"_ba;
        if (ext == "png"_L1) return "image/png"_ba;
        if (ext == "ico"_L1) return "image/x-icon"_ba;
        if (ext == "svg"_L1) return "image/svg+xml"_ba;
        if (ext == "mp3"_L1) return "audio/mpeg"_ba;
        return "application/octet-stream"_ba;
    }

protected:
    bool handleRequest(const QHttpServerRequest &request, QHttpServerResponder &responder) override
    {
        if (request.method() != QHttpServerRequest::Method::Get
            && request.method() != QHttpServerRequest::Method::Head)
            return false;

        QString path = request.url().path(QUrl::FullyDecoded);
        if (path.isEmpty() || path == "/"_L1)
            path = u"/index.html"_s;
        if (path.contains(".."_L1) || path.contains(u'\\') || path.contains(u'\0'))
            return false;

        QFile file(u":/web"_s + path);
        if (QFileInfo(file).isDir() || !file.open(QIODevice::ReadOnly))
            return false;

        QHttpHeaders headers;
        headers.append(QHttpHeaders::WellKnownHeader::ContentType, mimeType(path));
        // Remotes should pick up a new version as soon as the app is updated.
        headers.append(QHttpHeaders::WellKnownHeader::CacheControl, "no-cache"_ba);
        headers.append("X-Content-Type-Options"_ba, "nosniff"_ba);
        responder.write(file.readAll(), headers);
        return true;
    }

    void missingHandler(const QHttpServerRequest &, QHttpServerResponder &responder) override
    {
        responder.write("Not found\n"_ba, "text/plain; charset=utf-8"_ba,
                        QHttpServerResponder::StatusCode::NotFound);
    }
};

/* ------------------------------------------------------------------------ *
 * Clients
 * ------------------------------------------------------------------------ */

struct Gateway::Client {
    ClientInfo info;
    QWebSocket *socket = nullptr; // owned by the gateway (parented)
    QElapsedTimer lastSeen;
    QElapsedTimer bucketClock;
    double tokens = kRateBurst;
    bool warnedRate = false;

    bool takeToken()
    {
        tokens = std::min(kRateBurst, tokens + static_cast<double>(bucketClock.restart()) * kRatePerSecond / 1000.0);
        if (tokens < 1.0)
            return false;
        tokens -= 1.0;
        return true;
    }
};

Gateway::Gateway(QObject *parent)
    : QObject(parent), m_heartbeat(this), m_ping(this)
{
    m_heartbeat.setInterval(kHeartbeatMs);
    connect(&m_heartbeat, &QTimer::timeout, this, &Gateway::onHeartbeat);
    m_heartbeat.start();
    m_ping.setInterval(kPingMs);
    connect(&m_ping, &QTimer::timeout, this, &Gateway::onPingTick);
    m_ping.start();
}

Gateway::~Gateway()
{
    for (auto &[id, c] : m_clients) {
        c->socket->disconnect(this);
        c->socket->abort();
    }
    m_clients.clear();
}

bool Gateway::listen(const QHostAddress &address, quint16 port, QString *error)
{
    auto server = std::make_unique<WebServer>();
    auto *tcp = new QTcpServer(server.get());
    if (!tcp->listen(address, port)) {
        if (error)
            *error = u"Cannot listen on %1:%2: %3"_s.arg(address.toString()).arg(port).arg(tcp->errorString());
        return false;
    }
    if (!server->bind(tcp)) {
        if (error)
            *error = u"Cannot start the web server on port %1"_s.arg(port);
        return false;
    }
    connect(server.get(), &QAbstractHttpServer::newWebSocketConnection, this, &Gateway::onNewWebSocket);
    if (m_server) {
        // Moving to another port: stop listening on the old one, but keep its
        // server object until shutdown. Remotes connected through it stay
        // connected, and their sockets must not outlive the server's internals.
        for (QTcpServer *old : m_server->servers())
            old->close();
        m_retired.push_back(std::move(m_server));
    }
    m_server = std::move(server);
    return true;
}

quint16 Gateway::port() const
{
    if (!m_server)
        return 0;
    const auto ports = m_server->serverPorts();
    return ports.isEmpty() ? 0 : ports.first();
}

QList<ClientInfo> Gateway::clients() const
{
    QList<ClientInfo> out;
    for (const auto &[id, c] : m_clients)
        out.append(c->info);
    std::sort(out.begin(), out.end(),
              [](const ClientInfo &a, const ClientInfo &b) { return a.connectionId < b.connectionId; });
    return out;
}

static QByteArray compact(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

QByteArray Gateway::statusJson() const
{
    if (m_statusBase.isEmpty())
        return {};
    QJsonObject status = m_statusBase;
    status.insert("chat"_L1, m_chat);
    return compact(status);
}

void Gateway::setStatus(const QJsonObject &status)
{
    if (status == m_statusBase)
        return;
    m_statusBase = status;
    broadcast(statusJson());
}

void Gateway::setTally(const QJsonObject &tally)
{
    // Tally changes many times a second while a transition handle moves;
    // only the visible red/green/transition state is sent, and only on change.
    QByteArray json = compact(tally);
    if (json == m_tally)
        return;
    m_tally = std::move(json);
    broadcast(m_tally);
}

void Gateway::setChat(const QJsonArray &chat)
{
    m_chat = chat;
    broadcast(compact(QJsonObject{{"type"_L1, u"chat"_s}, {"chat"_L1, chat}}));
}

void Gateway::broadcastToV2(const QJsonObject &message)
{
    const QByteArray json = compact(message);
    for (auto &[id, c] : m_clients)
        if (c->info.v2)
            sendTo(*c, json);
}

void Gateway::onNewWebSocket()
{
    while (m_server->hasPendingWebSocketConnections()) {
        std::unique_ptr<QWebSocket> ws = m_server->nextPendingWebSocketConnection();
        if (!ws)
            continue;
        if (m_clients.size() >= static_cast<std::size_t>(kMaxClients)) {
            qCWarning(lcGateway) << "client limit reached; refusing" << ws->peerAddress();
            ws->close(QWebSocketProtocol::CloseCodeGoingAway);
            ws.release()->deleteLater();
            continue;
        }

        auto client = std::make_unique<Client>();
        client->socket = ws.release();
        client->socket->setParent(this);
        client->socket->setMaxAllowedIncomingMessageSize(kMaxMessageBytes);
        client->socket->setMaxAllowedIncomingFrameSize(kMaxMessageBytes);
        client->info.connectionId = m_nextConnectionId++;
        QHostAddress peer = client->socket->peerAddress();
        if (bool ok = false; peer.protocol() == QAbstractSocket::IPv6Protocol) {
            const QHostAddress v4(peer.toIPv4Address(&ok));
            if (ok)
                peer = v4;
        }
        client->info.address = peer.toString();
        client->info.connectedAt = QDateTime::currentDateTimeUtc();
        client->lastSeen.start();
        client->bucketClock.start();

        const int id = client->info.connectionId;
        QWebSocket *socket = client->socket;
        connect(socket, &QWebSocket::textMessageReceived, this, [this, id](const QString &text) {
            const auto it = m_clients.find(id);
            if (it != m_clients.end())
                onText(*it->second, text);
        });
        connect(socket, &QWebSocket::pong, this, [this, id](quint64 elapsedMs) {
            const auto it = m_clients.find(id);
            if (it == m_clients.end())
                return;
            it->second->lastSeen.restart();
            const int rtt = static_cast<int>(std::min<quint64>(elapsedMs, 60'000));
            if (rtt != it->second->info.rttMs) {
                it->second->info.rttMs = rtt;
                emit clientsChanged();
            }
        });
        // Queued: a failed write can emit disconnected() synchronously, and
        // dropping the client mid-broadcast would invalidate the iteration.
        connect(socket, &QWebSocket::disconnected, this, [this, id] { drop(id); }, Qt::QueuedConnection);

        Client &c = *client;
        m_clients.emplace(id, std::move(client));
        // Connect sequence: status, then tally (docs/protocol-v1.md).
        sendTo(c, statusJson());
        sendTo(c, m_tally);
        emit clientsChanged();
    }
}

bool Gateway::assignStation(int connectionId, std::optional<int> station)
{
    const auto it = m_clients.find(connectionId);
    if (it == m_clients.end() || !it->second->info.v2)
        return false;
    sendTo(*it->second, compact(QJsonObject{
        {"v"_L1, 2}, {"type"_L1, u"station.assign"_s},
        {"stationNumber"_L1, station ? QJsonValue(*station) : QJsonValue(QJsonValue::Null)}}));
    return true;
}

bool Gateway::disconnectClient(int connectionId)
{
    const auto it = m_clients.find(connectionId);
    if (it == m_clients.end())
        return false;
    // A v2 remote is told first, so it waits for the operator instead of
    // reconnecting. Forget the client now, but let the messages and the
    // close frame go out before the socket dies.
    if (it->second->info.v2)
        sendTo(*it->second, compact(QJsonObject{{"v"_L1, 2}, {"type"_L1, u"kicked"_s}}));
    QWebSocket *socket = it->second->socket;
    m_clients.erase(it);
    socket->disconnect(this);
    connect(socket, &QWebSocket::disconnected, socket, &QObject::deleteLater);
    QTimer::singleShot(3000, socket, [socket] {
        socket->abort();
        socket->deleteLater();
    });
    socket->close(QWebSocketProtocol::CloseCodeNormal, u"Disconnected by the admin"_s);
    emit clientsChanged();
    return true;
}

bool Gateway::sendToClient(int connectionId, const QJsonObject &message)
{
    const auto it = m_clients.find(connectionId);
    if (it == m_clients.end() || !it->second->info.v2)
        return false;
    QJsonObject withVersion = message;
    withVersion.insert("v"_L1, 2);
    sendTo(*it->second, compact(withVersion));
    return true;
}

void Gateway::drop(int connectionId)
{
    const auto it = m_clients.find(connectionId);
    if (it == m_clients.end())
        return;
    QWebSocket *socket = it->second->socket;
    m_clients.erase(it);
    socket->disconnect(this);
    socket->deleteLater();
    emit clientsChanged();
}

void Gateway::sendTo(Client &client, const QByteArray &json)
{
    if (!json.isEmpty() && client.socket->state() == QAbstractSocket::ConnectedState)
        client.socket->sendTextMessage(QString::fromUtf8(json));
}

void Gateway::broadcast(const QByteArray &json)
{
    if (json.isEmpty())
        return;
    const QString text = QString::fromUtf8(json);
    for (auto &[id, c] : m_clients)
        if (c->socket->state() == QAbstractSocket::ConnectedState)
            c->socket->sendTextMessage(text);
}

void Gateway::onHeartbeat()
{
    const QByteArray hb = compact(QJsonObject{
        {"v"_L1, 2}, {"type"_L1, u"hb"_s}, {"t"_L1, QDateTime::currentMSecsSinceEpoch()}});
    for (auto &[id, c] : m_clients)
        if (c->info.v2)
            sendTo(*c, hb);
}

void Gateway::onPingTick()
{
    QList<int> dead;
    for (auto &[id, c] : m_clients) {
        if (c->lastSeen.elapsed() > kDeadAfterMs)
            dead.append(id);
        else
            c->socket->ping();
    }
    for (int id : dead) {
        qCInfo(lcGateway) << "dropping unresponsive client" << id;
        const auto it = m_clients.find(id);
        QWebSocket *socket = it->second->socket;
        drop(id);
        socket->abort();
    }
}

/* ------------------------------------------------------------------------ *
 * Inbound messages
 * ------------------------------------------------------------------------ */

namespace {

/** v1 used Number(x): accept JSON numbers and numeric strings. */
std::optional<qint64> toInteger(const QJsonValue &v)
{
    if (v.isDouble()) {
        const double d = v.toDouble();
        if (std::isfinite(d) && d == std::floor(d) && std::abs(d) < 9.0e15)
            return static_cast<qint64>(d);
        return std::nullopt;
    }
    if (v.isString()) {
        bool ok = false;
        const qint64 n = v.toString().trimmed().toLongLong(&ok);
        if (ok)
            return n;
    }
    return std::nullopt;
}

std::optional<int> toStation(const QJsonValue &v)
{
    const auto n = toInteger(v);
    if (!n || *n < 1 || *n > 99)
        return std::nullopt;
    return static_cast<int>(*n);
}

QString toText(const QJsonValue &v)
{
    if (v.isString())
        return v.toString();
    if (v.isDouble())
        return QString::number(v.toDouble());
    return {};
}

} // namespace

void Gateway::onText(Client &client, const QString &text)
{
    client.lastSeen.restart();
    if (!client.takeToken()) {
        if (!client.warnedRate) {
            qCWarning(lcGateway) << "client" << client.info.connectionId << client.info.address
                                 << "exceeds the message rate; dropping messages";
            client.warnedRate = true;
        }
        return;
    }
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return;
    handle(client, doc.object());
}

void Gateway::handle(Client &client, const QJsonObject &msg)
{
    const QString type = msg.value("type"_L1).toString();

    if (type == "sendChat"_L1) {
        // Only operator messages: admin messages come from the native app.
        if (msg.value("from"_L1).toString() != "operator"_L1)
            return;
        const auto station = toStation(msg.value("operatorCamera"_L1));
        if (station)
            emit operatorChat(*station, toText(msg.value("text"_L1)));
        return;
    }

    if (type == "ackMessage"_L1) {
        const auto id = toInteger(msg.value("id"_L1));
        const auto station = toStation(msg.value("operatorCamera"_L1));
        if (id && station)
            emit operatorAck(*id, *station);
        return;
    }

    // ---- v2 (additive) ----
    if (type == "hello"_L1) {
        client.info.v2 = true;
        client.info.clientId = msg.value("clientId"_L1).toString().left(64);
        client.info.stationNumber = toStation(msg.value("stationNumber"_L1));
        sendTo(client, compact(QJsonObject{
            {"v"_L1, 2}, {"type"_L1, u"hb"_s}, {"t"_L1, QDateTime::currentMSecsSinceEpoch()}}));
        emit clientsChanged();
        return;
    }
    if (!client.info.v2)
        return;
    if (type == "station"_L1) {
        const auto station = toStation(msg.value("stationNumber"_L1));
        if (station != client.info.stationNumber) {
            client.info.stationNumber = station;
            emit clientsChanged();
        }
        return;
    }
    if (type == "audio.ready"_L1) {
        const bool ready = msg.value("ready"_L1).toBool();
        if (ready != client.info.audioReady) {
            client.info.audioReady = ready;
            emit clientsChanged();
        }
        return;
    }
    // ---- Push-to-talk signaling (see docs/protocol-v2.md) ----
    if (type == "rtc.start"_L1) {
        emit rtcRequested(client.info.connectionId);
        return;
    }
    if (type == "rtc.stop"_L1) {
        emit rtcStopped(client.info.connectionId);
        return;
    }
    if (type == "rtc.answer"_L1) {
        const QString sdp = msg.value("sdp"_L1).toString();
        if (!sdp.isEmpty())
            emit rtcAnswer(client.info.connectionId, sdp);
        return;
    }
    if (type == "rtc.ice"_L1) {
        const QString candidate = msg.value("candidate"_L1).toString().left(512);
        if (!candidate.isEmpty())
            emit rtcCandidate(client.info.connectionId, candidate, msg.value("mid"_L1).toString().left(32));
        return;
    }
    // Unknown types (and v1 admin messages such as saveCameras) are ignored.
}

} // namespace adv
