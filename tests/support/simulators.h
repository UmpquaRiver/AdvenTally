// SPDX-License-Identifier: GPL-3.0-or-later
//
// In-process stand-ins for the tally sources AdvenTally talks to, for tests
// and the source-sim tool: vMix's TCP API, OBS's obs-websocket v5, and a
// TSL UMD sender. Each speaks enough of the real protocol to exercise the
// adapters, including the ways connections go wrong.
#pragma once

#include "adapters/obs/obsmodel.h"
#include "adapters/vmix/vmixprotocol.h"

#include <QHostAddress>
#include <QObject>
#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>

#include <memory>

class QWebSocket;
class QWebSocketServer;

namespace adv::sim {

// ---- vMix ------------------------------------------------------------------

class VmixSim : public QObject {
    Q_OBJECT

public:
    explicit VmixSim(QObject *parent = nullptr);
    ~VmixSim() override;

    /** Listen on `port` (0: any free port). */
    bool listen(quint16 port = 0, const QHostAddress &address = QHostAddress::LocalHost);
    void close(); ///< stop listening and drop every client
    [[nodiscard]] quint16 port() const { return m_port; }
    [[nodiscard]] int clientCount() const { return int(m_clients.size()); }

    /** Inputs numbered from 1, with GUID keys "guid-<title>". */
    void setInputs(const QStringList &titles);
    void moveInput(int from, int to); ///< reorder (1-based), keys follow
    void renameInput(int number, const QString &title);
    /** program/preview by input number, 0 = none. */
    void setTally(int program, int preview);
    void setTallyDigits(const QList<int> &digits);
    /** Stop answering anything, as a hung vMix would. */
    void setSilent(bool silent) { m_silent = silent; }
    [[nodiscard]] QString keyOf(int number) const;

private:
    struct Input {
        QString key;
        QString title;
    };
    void onConnection();
    void onLine(QTcpSocket *client, const QByteArray &line);
    void broadcastTally();
    [[nodiscard]] QByteArray tallyLine() const;
    [[nodiscard]] QByteArray xml() const;

    QTcpServer m_server;
    quint16 m_port = 0;
    QList<QPointer<QTcpSocket>> m_clients;
    QSet<QTcpSocket *> m_subscribed;
    QList<Input> m_inputs;
    QList<int> m_tally;
    bool m_silent = false;
};

// ---- OBS -------------------------------------------------------------------

class ObsSim : public QObject {
    Q_OBJECT

public:
    explicit ObsSim(QObject *parent = nullptr);
    ~ObsSim() override;

    bool listen(quint16 port = 0, const QHostAddress &address = QHostAddress::LocalHost);
    void close();
    [[nodiscard]] quint16 port() const { return m_port; }
    [[nodiscard]] int clientCount() const;

    void setPassword(const QString &password) { m_password = password; }

    /** Replace everything. Scenes listed in OBS UI order (top first). */
    void setScenes(const QStringList &scenes);
    /** Contents of a scene or group. */
    void setItems(const QString &scene, const QList<obs::SceneItem> &items);
    void setProgram(const QString &scene, bool withTransition = false);
    void endTransition();
    void setStudioMode(bool on);
    void setPreview(const QString &scene);
    void setItemEnabled(const QString &scene, int itemId, bool enabled);
    void renameScene(const QString &from, const QString &to);

private:
    void onConnection();
    void onMessage(QWebSocket *client, const QString &text);
    void send(QWebSocket *client, int op, const QJsonObject &d);
    void emitEvent(const QString &type, const QJsonObject &data);
    [[nodiscard]] QJsonObject respond(const QString &type, const QJsonObject &data, bool &ok);

    std::unique_ptr<QWebSocketServer> m_server;
    quint16 m_port = 0;
    QList<QPointer<QWebSocket>> m_clients;
    QSet<QWebSocket *> m_identified;
    QString m_password;
    QString m_salt = QStringLiteral("c2FsdHNhbHQ=");
    QString m_challenge = QStringLiteral("Y2hhbGxlbmdl");
    obs::Model m_model;
    bool m_studio = false;
    int m_authFailedCode = 4009;
};

// ---- TSL ---------------------------------------------------------------------

/** Sends TSL to an AdvenTally listener, over UDP or TCP. */
class TslSender : public QObject {
    Q_OBJECT

public:
    explicit TslSender(QObject *parent = nullptr) : QObject(parent) {}

    enum class Transport { Udp, Tcp };
    void setTarget(const QHostAddress &host, quint16 port, Transport transport, int version);
    /** TCP: connect (and wait up to `ms`). */
    bool connectNow(int ms = 3000);
    void disconnectNow();
    [[nodiscard]] bool isConnected() const;

    /** Send one display's state (v3.1 tally 1 = program, 2 = preview; v5.0 left lamp red/green). */
    void sendDisplay(quint16 index, const QString &text, bool program, bool preview, quint16 screen = 0);
    void sendRaw(const QByteArray &bytes);

private:
    QHostAddress m_host;
    quint16 m_port = 0;
    Transport m_transport = Transport::Udp;
    int m_version = 5;
    QUdpSocket m_udp;
    QTcpSocket m_tcp;
};

} // namespace adv::sim
