// SPDX-License-Identifier: GPL-3.0-or-later
#include "sources/vmixadapter.h"

#include <QTcpSocket>

using namespace Qt::StringLiterals;

namespace adv {

VmixAdapter::VmixAdapter(QObject *parent)
    : SourceAdapter(parent), m_tick(this), m_retry(this)
{
    connect(&m_tick, &QTimer::timeout, this, &VmixAdapter::onTick);
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &VmixAdapter::connectNow);
}

VmixAdapter::~VmixAdapter() = default;

void VmixAdapter::doStart(const QVariantMap &params)
{
    m_running = false;
    dropConnection(QString());
    m_backoff.reset();
    m_host = params.value(u"host"_s).toString().trimmed();
    const int port = params.value(u"port"_s, int(vmix::kDefaultPort)).toInt();
    m_port = (port > 0 && port < 65536) ? static_cast<quint16>(port) : vmix::kDefaultPort;
    m_lastInputs.clear();
    m_tallySent = false;
    if (m_host.isEmpty()) {
        emit statusChanged(SourceStatus::Failed, u"No vMix address set"_s);
        return;
    }
    m_running = true;
    connectNow();
}

void VmixAdapter::doStop()
{
    m_running = false;
    dropConnection(QString());
    emit statusChanged(SourceStatus::Disabled, QString());
}

void VmixAdapter::connectNow()
{
    if (!m_running)
        return;
    dropConnection(QString());
    emit statusChanged(SourceStatus::Connecting, u"Connecting to %1:%2"_s.arg(m_host).arg(m_port));
    m_socket = new QTcpSocket(this);
    m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    connect(m_socket, &QTcpSocket::connected, this, &VmixAdapter::onConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &VmixAdapter::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, [this] { dropConnection(u"vMix closed the connection"_s); });
    connect(m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        dropConnection(m_socket ? m_socket->errorString() : QString());
    });
    m_lastHeard.start();
    m_lastPing.invalidate();
    m_tick.start(std::min(500, m_timing.heartbeatMs));
    m_socket->connectToHost(m_host, m_port);
}

void VmixAdapter::dropConnection(const QString &why)
{
    m_tick.stop();
    if (m_socket) {
        QTcpSocket *s = m_socket;
        m_socket = nullptr;
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }
    m_parser = {};
    m_state.reset();
    m_tally.clear();
    m_haveTally = false;
    m_xmlPending = false;
    const bool wasConnected = m_connected;
    m_connected = false;
    if (!m_running)
        return;
    if (!why.isNull() || wasConnected) {
        emit statusChanged(SourceStatus::Connecting, why.isEmpty() ? u"Connection lost; retrying"_s
                                                                  : u"%1; retrying"_s.arg(why));
        m_retry.start(m_backoff.next());
    }
}

void VmixAdapter::onConnected()
{
    m_lastHeard.start();
    send("SUBSCRIBE TALLY");
    send("TALLY");
    requestXml();
}

void VmixAdapter::send(const QByteArray &command)
{
    if (m_socket)
        m_socket->write(command + "\r\n");
}

void VmixAdapter::requestXml()
{
    if (m_xmlPending)
        return;
    m_xmlPending = true;
    m_lastXml.start();
    send("XML");
}

void VmixAdapter::onTick()
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState) {
        if (m_lastHeard.isValid() && m_lastHeard.elapsed() > m_timing.deadAfterMs)
            dropConnection(u"No answer from %1:%2"_s.arg(m_host).arg(m_port));
        return;
    }
    if (m_lastHeard.elapsed() > m_timing.deadAfterMs) {
        dropConnection(u"vMix stopped responding"_s);
        return;
    }
    if (m_lastHeard.elapsed() >= m_timing.heartbeatMs
        && (!m_lastPing.isValid() || m_lastPing.elapsed() >= m_timing.heartbeatMs)) {
        m_lastPing.start();
        send("VERSION");
    }
    if (!m_xmlPending && m_lastXml.isValid() && m_lastXml.elapsed() >= m_timing.xmlRefreshMs)
        requestXml();
}

void VmixAdapter::onReadyRead()
{
    if (!m_socket)
        return;
    const QByteArray data = m_socket->readAll();
    m_lastHeard.start();
    const auto messages = m_parser.feed(data);
    if (m_parser.failed()) {
        dropConnection(u"Unexpected data from vMix"_s);
        return;
    }
    bool changed = false;
    for (const auto &m : messages) {
        if (m.command == "TALLY"_L1 && m.status == "OK"_L1) {
            m_tally = vmix::parseTally(m.detail);
            m_haveTally = true;
            changed = true;
            // Inputs may have been added, removed or reordered: confirm.
            requestXml();
        } else if (m.command == "XML"_L1) {
            m_xmlPending = false;
            if (auto state = vmix::parseXml(m.detail)) {
                m_state = std::move(state);
                changed = true;
            }
        }
    }
    if (changed && m_socket)
        publish();
}

void VmixAdapter::publish()
{
    if (!m_state || !m_haveTally)
        return; // not ready until both have arrived
    const auto inputs = inputsFor(*m_state);
    if (!m_connected || inputs != m_lastInputs) {
        m_lastInputs = inputs;
        emit inputsChanged(inputs);
    }
    const auto tally = tallyFor(*m_state, m_tally);
    if (!m_tallySent || !m_connected || tally != m_lastTally) {
        m_lastTally = tally;
        m_tallySent = true;
        emit tallyChanged(tally);
    }
    if (!m_connected) {
        m_connected = true;
        m_backoff.reset();
        QString detail = u"vMix"_s;
        if (!m_state->edition.isEmpty())
            detail += u" "_s + m_state->edition;
        if (!m_state->version.isEmpty())
            detail += u" "_s + m_state->version;
        emit statusChanged(SourceStatus::Connected, detail);
    }
}

QList<SourceInput> VmixAdapter::inputsFor(const vmix::State &state)
{
    QList<SourceInput> out;
    for (const auto &in : state.inputs) {
        const QString key = in.key.isEmpty() ? QString::number(in.number) : in.key;
        const QString title = in.title.isEmpty() ? u"Input %1"_s.arg(in.number) : in.title;
        const QString shortName = in.shortTitle.isEmpty() ? title.left(8) : in.shortTitle;
        out.append({key, title, shortName});
    }
    return out;
}

SourceTally VmixAdapter::tallyFor(const vmix::State &state, const QList<int> &tally)
{
    SourceTally t;
    for (const auto &in : state.inputs) {
        const qsizetype i = in.number - 1;
        if (i < 0 || i >= tally.size() || tally[i] == 0)
            continue;
        const QString key = in.key.isEmpty() ? QString::number(in.number) : in.key;
        auto &f = t.byInput[key];
        if (tally[i] == 1)
            f.program = true;
        else
            f.preview = true;
    }
    return t;
}

} // namespace adv
