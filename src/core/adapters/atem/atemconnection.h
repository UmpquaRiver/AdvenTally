// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "adapters/atem/atemprotocol.h"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QObject>
#include <QTimer>
#include <QUdpSocket>

namespace adv::atem {

/**
 * One UDP session with an ATEM switcher (read-only: AdvenTally never sends
 * switcher commands). Handles the handshake, in-order acknowledgement,
 * keep-alive timeout and automatic reconnection.
 *
 * Lives on whichever thread owns it; all I/O is asynchronous.
 */
class AtemConnection : public QObject {
    Q_OBJECT

public:
    enum class Status { Disconnected, Connecting, Connected };
    Q_ENUM(Status)

    /** No packet for this long means the switcher is gone. */
    static constexpr int kTimeoutMs = 5000;
    /** Hello is resent this often until the switcher answers. */
    static constexpr int kHelloRetryMs = 1000;

    explicit AtemConnection(QObject *parent = nullptr);
    ~AtemConnection() override;

    /** Connect (and keep reconnecting) to host, which may be an IP or a hostname. */
    void connectTo(const QString &host, quint16 port = kDefaultPort);
    /** Stop and stay disconnected. */
    void disconnectFrom();

    [[nodiscard]] Status status() const { return m_status; }
    /** Valid once status() == Connected. Reset on every new session. */
    [[nodiscard]] const SwitcherState &state() const { return m_state; }

signals:
    void statusChanged(adv::atem::AtemConnection::Status status);
    /** Emitted after each packet that changed state, once the initial dump is complete. */
    void stateChanged(unsigned changes);
    void errorOccurred(const QString &message);

private:
    void resolveAndStart();
    void startHandshake();
    void sendHello();
    void onReadyRead();
    void onTick();
    void handleDatagram(QByteArrayView datagram);
    void setStatus(Status status);

    QUdpSocket m_socket;
    QTimer m_tick;
    QElapsedTimer m_lastHeard;
    QElapsedTimer m_lastHello;

    QString m_host;
    QHostAddress m_address;
    quint16 m_port = kDefaultPort;
    bool m_wanted = false;
    int m_lookupId = -1;

    std::uint16_t m_sessionId = 0;
    std::uint16_t m_lastRemotePacketId = 0;
    bool m_sessionOpen = false;

    SwitcherState m_state;
    Status m_status = Status::Disconnected;
};

} // namespace adv::atem
