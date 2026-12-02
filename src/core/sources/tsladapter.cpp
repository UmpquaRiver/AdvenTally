// SPDX-License-Identifier: GPL-3.0-or-later
#include "sources/tsladapter.h"

#include <QHostAddress>
#include <QNetworkDatagram>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>

using namespace Qt::StringLiterals;

namespace adv {

namespace {

constexpr int kMaxTcpClients = 16;

QString keyFor(quint16 screen, quint16 index)
{
    return screen == 0 ? QString::number(index) : u"%1:%2"_s.arg(screen).arg(index);
}

QString senderText(const QHostAddress &address)
{
    bool v4 = false;
    const quint32 ip4 = address.toIPv4Address(&v4);
    return v4 ? QHostAddress(ip4).toString() : address.toString();
}

void addLamp(SourceTally::Flags &f, int lamp)
{
    if (lamp == tsl::Red || lamp == tsl::Amber)
        f.program = true;
    if (lamp == tsl::Green || lamp == tsl::Amber)
        f.preview = true;
}

} // namespace

TslAdapter::TslAdapter(QObject *parent)
    : SourceAdapter(parent), m_silence(this)
{
    m_silence.setSingleShot(true);
    connect(&m_silence, &QTimer::timeout, this, [this] {
        m_silent = true;
        updateStatus();
    });
}

TslAdapter::~TslAdapter() = default;

SourceTally::Flags TslAdapter::flagsFor(const tsl::DisplayUpdate &u, const Mapping &m)
{
    SourceTally::Flags f;
    if (u.version == 3) {
        auto bit = [&u](int n) { return n >= 1 && n <= 4 && u.tally[static_cast<std::size_t>(n - 1)] != 0; };
        f.program = bit(m.programTally);
        f.preview = bit(m.previewTally);
        return f;
    }
    // v5.0: tally = {right, text, left}.
    if (m.lamp == "right"_L1 || m.lamp == "any"_L1)
        addLamp(f, u.tally[0]);
    if (m.lamp == "text"_L1 || m.lamp == "any"_L1)
        addLamp(f, u.tally[1]);
    if (m.lamp == "left"_L1 || m.lamp == "any"_L1)
        addLamp(f, u.tally[2]);
    return f;
}

void TslAdapter::doStart(const QVariantMap &params)
{
    closeAll();
    m_mapping.version = params.value(u"protocol"_s).toString() == "tsl31"_L1 ? 3 : 5;
    m_mapping.programTally = params.value(u"programTally"_s, 1).toInt();
    m_mapping.previewTally = params.value(u"previewTally"_s, 2).toInt();
    m_mapping.lamp = params.value(u"lamp"_s, u"any"_s).toString();
    m_tcp = params.value(u"transport"_s).toString() == "tcp"_L1;
    const int port = params.value(u"port"_s, 8900).toInt();
    m_timeoutSec = std::clamp(params.value(u"timeout"_s, 0).toInt(), 0, 3600);
    m_displays.clear();
    m_lastInputs.clear();
    m_lastTally = {};
    m_tallySent = false;
    m_heard = false;
    m_silent = false;
    m_lastSender.clear();
    m_statusSent = false;

    if (port < 1 || port > 65535) {
        emit statusChanged(SourceStatus::Failed, u"Choose a port between 1 and 65535"_s);
        return;
    }
    m_port = static_cast<quint16>(port);

    QString error;
    if (m_tcp) {
        m_server = new QTcpServer(this);
        connect(m_server, &QTcpServer::newConnection, this, &TslAdapter::acceptConnections);
        if (!m_server->listen(QHostAddress::Any, m_port))
            error = m_server->errorString();
    } else {
        m_udp = new QUdpSocket(this);
        connect(m_udp, &QUdpSocket::readyRead, this, &TslAdapter::readDatagrams);
        if (!m_udp->bind(QHostAddress::Any, m_port, QAbstractSocket::DontShareAddress))
            error = m_udp->errorString();
    }
    if (!error.isEmpty()) {
        closeAll();
        emit statusChanged(SourceStatus::Failed,
                           u"Cannot listen on %1 port %2: %3"_s.arg(m_tcp ? u"TCP"_s : u"UDP"_s).arg(port).arg(error));
        return;
    }
    // Inputs appear as senders mention them; start from an empty list.
    emit inputsChanged({});
    updateStatus();
}

void TslAdapter::doStop()
{
    closeAll();
    m_statusSent = false;
    emit statusChanged(SourceStatus::Disabled, QString());
}

void TslAdapter::closeAll()
{
    m_silence.stop();
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        it.key()->disconnect(this);
        it.key()->abort();
        it.key()->deleteLater();
    }
    m_clients.clear();
    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
    if (m_udp) {
        m_udp->close();
        m_udp->deleteLater();
        m_udp = nullptr;
    }
}

QString TslAdapter::listeningText() const
{
    return u"Listening for TSL %1 on %2 port %3"_s.arg(m_mapping.version == 3 ? u"3.1"_s : u"5.0"_s,
                                                        m_tcp ? u"TCP"_s : u"UDP"_s)
        .arg(m_port);
}

void TslAdapter::updateStatus()
{
    const bool live = m_heard && !m_silent && (!m_tcp || !m_clients.isEmpty());
    auto report = [this](SourceStatus status, const QString &detail) {
        if (m_statusSent && status == m_lastStatus && detail == m_lastDetail)
            return;
        m_statusSent = true;
        m_lastStatus = status;
        m_lastDetail = detail;
        emit statusChanged(status, detail);
    };
    if (live) {
        report(SourceStatus::Connected,
               u"TSL %1 from %2"_s.arg(m_mapping.version == 3 ? u"3.1"_s : u"5.0"_s, m_lastSender));
        return;
    }
    QString detail = listeningText();
    if (m_silent)
        detail += u" · nothing received for %1 s"_s.arg(m_timeoutSec);
    else if (m_tcp && !m_clients.isEmpty())
        detail += u" · %1 connected, waiting for data"_s.arg(m_clients.size());
    else
        detail += u" · waiting for a sender"_s;
    report(SourceStatus::Connecting, detail);
}

void TslAdapter::readDatagrams()
{
    while (m_udp && m_udp->hasPendingDatagrams()) {
        const QNetworkDatagram dg = m_udp->receiveDatagram(tsl::kV50MaxPacket + 1);
        const QByteArray data = dg.data();
        QList<tsl::DisplayUpdate> updates;
        if (m_mapping.version == 3) {
            updates = tsl::parseV31Datagram(data);
        } else if (auto parsed = tsl::parseV50Packet(data)) {
            updates = *parsed;
        } else {
            continue;
        }
        handle(updates, senderText(dg.senderAddress()));
    }
}

void TslAdapter::acceptConnections()
{
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket *socket = m_server->nextPendingConnection();
        if (m_clients.size() >= kMaxTcpClients) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        socket->setParent(this);
        auto decoder = std::make_shared<DecoderVariant>(
            m_mapping.version == 3 ? DecoderVariant(tsl::V31StreamDecoder{}) : DecoderVariant(tsl::V50StreamDecoder{}));
        m_clients.insert(socket, decoder);
        const QString from = senderText(socket->peerAddress());
        connect(socket, &QTcpSocket::readyRead, this, [this, socket, decoder, from] {
            const QByteArray data = socket->readAll();
            const auto updates = std::visit([&data](auto &d) { return d.feed(data); }, *decoder);
            handle(updates, from);
        });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
            if (m_clients.remove(socket)) {
                socket->deleteLater();
                updateStatus();
            }
        });
        updateStatus();
    }
}

void TslAdapter::handle(const QList<tsl::DisplayUpdate> &updates, const QString &from)
{
    if (updates.isEmpty())
        return;
    bool inputsDirty = false;
    QList<QString> added;
    for (const auto &u : updates)
        apply(u, added, inputsDirty);
    inputsDirty = inputsDirty || !added.isEmpty();

    m_heard = true;
    m_silent = false;
    m_lastSender = from;
    if (m_timeoutSec > 0)
        m_silence.start(m_timeoutSec * 1000);

    publish(inputsDirty);
    updateStatus();
}

void TslAdapter::apply(const tsl::DisplayUpdate &u, QList<QString> &added, bool &namesChanged)
{
    const auto flags = flagsFor(u, m_mapping);
    const bool allScreens = u.screen == tsl::kBroadcast;
    if (u.index == tsl::kBroadcast || allScreens) {
        // Broadcast: applies to every display we know on that screen (or all).
        for (auto &[key, display] : m_displays) {
            if (!allScreens && key.first != u.screen)
                continue;
            if (u.index != tsl::kBroadcast && key.second != u.index)
                continue;
            display.flags = flags;
        }
        return;
    }
    const std::pair<quint16, quint16> key{u.screen, u.index};
    auto it = m_displays.find(key);
    if (it == m_displays.end()) {
        it = m_displays.emplace(key, Display{}).first;
        added.append(keyFor(u.screen, u.index));
    }
    if (u.text && !u.text->isEmpty() && it->second.name != *u.text) {
        it->second.name = *u.text;
        namesChanged = true;
    }
    it->second.flags = flags;
}

void TslAdapter::publish(bool inputsDirty)
{
    if (inputsDirty) {
        QList<SourceInput> inputs;
        for (const auto &[key, display] : m_displays) {
            const QString k = keyFor(key.first, key.second);
            const QString fallback = key.first == 0 ? u"Display %1"_s.arg(key.second)
                                                    : u"Screen %1 display %2"_s.arg(key.first).arg(key.second);
            const QString name = display.name.isEmpty() ? fallback : display.name;
            inputs.append({k, name, display.name.isEmpty() ? k : display.name.left(8)});
        }
        if (inputs != m_lastInputs) {
            m_lastInputs = inputs;
            emit inputsChanged(inputs);
        }
    }
    SourceTally tally;
    for (const auto &[key, display] : m_displays)
        if (display.flags.program || display.flags.preview)
            tally.byInput.insert(keyFor(key.first, key.second), display.flags);
    if (!m_tallySent || tally != m_lastTally) {
        m_lastTally = tally;
        m_tallySent = true;
        emit tallyChanged(tally);
    }
}

} // namespace adv
