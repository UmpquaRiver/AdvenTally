// SPDX-License-Identifier: GPL-3.0-or-later
#include "adapters/atem/atemconnection.h"

#include <QHostInfo>
#include <QNetworkDatagram>

using namespace Qt::StringLiterals;

namespace adv::atem {
namespace {

/** True if packetId is at or before ackId (15-bit wrap-around aware), as in atem-connection. */
bool isCoveredByAck(std::uint16_t ackId, std::uint16_t packetId)
{
    constexpr int tolerance = kMaxPacketId / 2;
    const int a = ackId;
    const int p = packetId;
    const bool shortlyBefore = p < a && p + tolerance > a;
    const bool shortlyAfter = p > a && p < a + tolerance;
    const bool beforeWrap = p > a + tolerance;
    return p == a || ((shortlyBefore || beforeWrap) && !shortlyAfter);
}

} // namespace

AtemConnection::AtemConnection(QObject *parent)
    : QObject(parent), m_socket(this), m_tick(this)
{
    // m_socket and m_tick are parented so moveToThread() takes them along.
    m_tick.setInterval(250);
    connect(&m_tick, &QTimer::timeout, this, &AtemConnection::onTick);
    connect(&m_socket, &QUdpSocket::readyRead, this, &AtemConnection::onReadyRead);
}

AtemConnection::~AtemConnection()
{
    if (m_lookupId >= 0)
        QHostInfo::abortHostLookup(m_lookupId);
}

void AtemConnection::connectTo(const QString &host, quint16 port)
{
    disconnectFrom();
    m_host = host.trimmed();
    m_port = port;
    m_wanted = !m_host.isEmpty();
    if (!m_wanted)
        return;
    setStatus(Status::Connecting);
    m_tick.start();
    resolveAndStart();
}

void AtemConnection::disconnectFrom()
{
    m_wanted = false;
    m_tick.stop();
    if (m_lookupId >= 0) {
        QHostInfo::abortHostLookup(m_lookupId);
        m_lookupId = -1;
    }
    m_socket.close();
    m_sessionOpen = false;
    m_state = {};
    setStatus(Status::Disconnected);
}

void AtemConnection::resolveAndStart()
{
    if (QHostAddress literal; literal.setAddress(m_host)) {
        m_address = literal;
        startHandshake();
        return;
    }
    if (m_lookupId >= 0)
        return; // lookup already in flight
    m_lookupId = QHostInfo::lookupHost(m_host, this, [this](const QHostInfo &info) {
        m_lookupId = -1;
        if (!m_wanted)
            return;
        for (const QHostAddress &a : info.addresses()) {
            if (a.protocol() == QAbstractSocket::IPv4Protocol) {
                m_address = a;
                startHandshake();
                return;
            }
        }
        emit errorOccurred(u"Cannot resolve \"%1\": %2"_s.arg(m_host, info.errorString()));
        m_lastHello.start(); // retry from onTick
    });
}

void AtemConnection::startHandshake()
{
    m_sessionOpen = false;
    m_sessionId = 0;
    m_lastRemotePacketId = 0;
    m_state = {};
    if (m_socket.state() != QAbstractSocket::BoundState && !m_socket.bind(QHostAddress::AnyIPv4, 0)) {
        emit errorOccurred(u"Cannot open UDP socket: %1"_s.arg(m_socket.errorString()));
    }
    m_lastHeard.start();
    sendHello();
}

void AtemConnection::sendHello()
{
    m_lastHello.start();
    if (!m_address.isNull())
        m_socket.writeDatagram(buildHello(), m_address, m_port);
}

void AtemConnection::onTick()
{
    if (!m_wanted)
        return;

    if (m_address.isNull()) {
        if (m_lastHello.isValid() && m_lastHello.elapsed() >= kHelloRetryMs)
            resolveAndStart();
        return;
    }

    if (!m_sessionOpen) {
        if (m_lastHello.elapsed() >= kHelloRetryMs)
            sendHello();
        return;
    }

    if (m_lastHeard.elapsed() > kTimeoutMs) {
        // Never leave stale tally showing: report the loss, then start over.
        emit errorOccurred(u"No response from switcher for %1 ms"_s.arg(kTimeoutMs));
        setStatus(Status::Connecting);
        startHandshake();
    }
}

void AtemConnection::onReadyRead()
{
    while (m_socket.hasPendingDatagrams()) {
        const QNetworkDatagram dg = m_socket.receiveDatagram();
        if (!m_wanted || dg.senderPort() != m_port)
            continue;
        // Compare as IPv4 so "::ffff:a.b.c.d" and "a.b.c.d" match.
        if (dg.senderAddress().toIPv4Address() != m_address.toIPv4Address())
            continue;
        handleDatagram(dg.data());
    }
}

void AtemConnection::handleDatagram(QByteArrayView datagram)
{
    const auto header = parseHeader(datagram);
    if (!header)
        return;

    m_lastHeard.start();
    m_sessionId = header->sessionId;

    if (header->flags & Flag::NewSessionId) {
        // Switcher accepted the hello. Acknowledge; the initial state dump follows.
        m_sessionOpen = true;
        m_lastRemotePacketId = header->packetId;
        m_socket.writeDatagram(buildAck(m_sessionId, header->packetId), m_address, m_port);
        return;
    }
    if (!m_sessionOpen || !(header->flags & Flag::AckRequest))
        return;

    const auto expected = static_cast<std::uint16_t>((m_lastRemotePacketId + 1) % kMaxPacketId);
    if (header->packetId != expected) {
        // Duplicate of something already processed: re-ack it. A gap is left
        // un-acked so the switcher retransmits in order.
        if (isCoveredByAck(m_lastRemotePacketId, header->packetId))
            m_socket.writeDatagram(buildAck(m_sessionId, m_lastRemotePacketId), m_address, m_port);
        return;
    }

    m_lastRemotePacketId = expected;
    m_socket.writeDatagram(buildAck(m_sessionId, expected), m_address, m_port);

    unsigned changes = NoChange;
    for (const RawCommand &cmd : splitCommands(datagram.sliced(kHeaderSize)))
        changes |= applyCommand(m_state, cmd);

    if (changes & InitCompleted) {
        setStatus(Status::Connected);
        emit stateChanged(changes | InfoChanged | InputsChanged | MixEffectChanged | TallyChanged);
    } else if (changes != NoChange && m_status == Status::Connected) {
        emit stateChanged(changes);
    }
}

void AtemConnection::setStatus(Status status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged(status);
}

} // namespace adv::atem
