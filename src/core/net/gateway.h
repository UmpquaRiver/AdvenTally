// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

#include <memory>
#include <unordered_map>
#include <vector>
#include <optional>

class QWebSocket;

namespace adv {

class WebServer;

/** A connected web remote, as the admin sees it. */
struct ClientInfo {
    int connectionId = 0;
    QString address;
    QDateTime connectedAt;
    bool v2 = false;                   ///< sent `hello`
    QString clientId;                  ///< v2: persistent per-device id
    std::optional<int> stationNumber;  ///< v2: which station the remote shows
    bool audioReady = false;           ///< v2: audio unlocked and playing
    int rttMs = -1;                    ///< last WebSocket ping round trip; -1 unknown

    friend bool operator==(const ClientInfo &, const ClientInfo &) = default;
};

/**
 * The web-remote server: static files and the WebSocket protocol (v1 plus
 * the additive v2 messages), on one port.
 *
 * The gateway has no admin surface. Clients can only send operator chat,
 * acknowledgements, and v2 presence. Every inbound message is size- and
 * rate-limited, and anything malformed is dropped without closing the socket.
 */
class Gateway : public QObject {
    Q_OBJECT

public:
    static constexpr int kHeartbeatMs = 1000;    ///< v2 `hb` interval
    static constexpr int kPingMs = 5000;         ///< WebSocket ping frames
    static constexpr int kDeadAfterMs = 15000;   ///< no traffic/pong: drop the client
    static constexpr int kMaxMessageBytes = 16 * 1024;
    static constexpr int kMaxClients = 250;
    static constexpr double kRatePerSecond = 20.0;
    static constexpr double kRateBurst = 40.0;

    explicit Gateway(QObject *parent = nullptr);
    ~Gateway() override;

    /**
     * Open the web port. May be called again to move to another port: the
     * new port opens first, connected remotes stay connected, and on
     * failure the old port keeps serving.
     * @return false (and sets *error) if the port cannot be opened.
     */
    bool listen(const QHostAddress &address, quint16 port, QString *error = nullptr);
    [[nodiscard]] quint16 port() const;

    /**
     * Latest snapshots, sent to every new client and broadcast when they
     * change. The `chat` field of `status` is filled in by the gateway.
     */
    void setStatus(const QJsonObject &status);
    void setTally(const QJsonObject &tally);
    void setChat(const QJsonArray &chat);

    /** Tell v2 clients the admin started or stopped talking (Phase 4). */
    void broadcastToV2(const QJsonObject &message);
    /** Send one v2 message to one remote. @return false if it is gone or not v2. */
    bool sendToClient(int connectionId, const QJsonObject &message);

    [[nodiscard]] QList<ClientInfo> clients() const;

    /** Ask a v2 remote to show a station (nullopt: all cameras). @return false if not a v2 client. */
    bool assignStation(int connectionId, std::optional<int> station);
    /** Close a remote's connection. v2 remotes wait for the operator before reconnecting. */
    bool disconnectClient(int connectionId);

signals:
    void operatorChat(int station, const QString &text);
    void operatorAck(qint64 messageId, int station);
    void clientsChanged();
    /** Push-to-talk signaling (v2): the remote wants audio, answers, or adds an ICE candidate. */
    void rtcRequested(int connectionId);
    void rtcStopped(int connectionId);
    void rtcAnswer(int connectionId, const QString &sdp);
    void rtcCandidate(int connectionId, const QString &candidate, const QString &mid);

private:
    struct Client;

    void onNewWebSocket();
    void onText(Client &client, const QString &text);
    void handle(Client &client, const QJsonObject &msg);
    void sendTo(Client &client, const QByteArray &json);
    void broadcast(const QByteArray &json);
    void onHeartbeat();
    void onPingTick();
    void drop(int connectionId);

    std::unique_ptr<WebServer> m_server;
    std::vector<std::unique_ptr<WebServer>> m_retired; ///< earlier ports (see listen())
    std::unordered_map<int, std::unique_ptr<Client>> m_clients;
    int m_nextConnectionId = 1;
    [[nodiscard]] QByteArray statusJson() const;

    QJsonObject m_statusBase;
    QJsonArray m_chat;
    QByteArray m_tally;
    QTimer m_heartbeat;
    QTimer m_ping;
};

} // namespace adv
