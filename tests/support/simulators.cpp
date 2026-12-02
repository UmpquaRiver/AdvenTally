// SPDX-License-Identifier: GPL-3.0-or-later
#include "simulators.h"

#include "adapters/tsl/tslprotocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QWebSocket>
#include <QWebSocketServer>
#include <QXmlStreamWriter>

using namespace Qt::StringLiterals;

namespace adv::sim {

// ---- vMix ------------------------------------------------------------------

VmixSim::VmixSim(QObject *parent) : QObject(parent), m_server(this)
{
    connect(&m_server, &QTcpServer::newConnection, this, &VmixSim::onConnection);
    setInputs({u"Camera 1"_s, u"Camera 2"_s, u"Camera 3"_s});
}

VmixSim::~VmixSim() { close(); }

bool VmixSim::listen(quint16 port, const QHostAddress &address)
{
    if (!m_server.listen(address, port))
        return false;
    m_port = m_server.serverPort();
    return true;
}

void VmixSim::close()
{
    m_server.close();
    for (const auto &c : std::as_const(m_clients))
        if (c) {
            c->disconnect(this);
            c->abort();
            c->deleteLater();
        }
    m_clients.clear();
    m_subscribed.clear();
}

void VmixSim::setInputs(const QStringList &titles)
{
    m_inputs.clear();
    for (const auto &t : titles)
        m_inputs.append({u"guid-"_s + t, t});
    m_tally = QList<int>(m_inputs.size(), 0);
    broadcastTally();
}

void VmixSim::moveInput(int from, int to)
{
    m_inputs.move(from - 1, to - 1);
    m_tally.move(from - 1, to - 1);
    broadcastTally();
}

void VmixSim::renameInput(int number, const QString &title)
{
    m_inputs[number - 1].title = title;
}

void VmixSim::setTally(int program, int preview)
{
    QList<int> digits(m_inputs.size(), 0);
    if (preview > 0 && preview <= digits.size())
        digits[preview - 1] = 2;
    if (program > 0 && program <= digits.size())
        digits[program - 1] = 1;
    setTallyDigits(digits);
}

void VmixSim::setTallyDigits(const QList<int> &digits)
{
    m_tally = digits;
    broadcastTally();
}

QString VmixSim::keyOf(int number) const { return m_inputs.value(number - 1).key; }

void VmixSim::onConnection()
{
    while (m_server.hasPendingConnections()) {
        QTcpSocket *c = m_server.nextPendingConnection();
        m_clients.append(c);
        auto buffer = std::make_shared<QByteArray>();
        connect(c, &QTcpSocket::readyRead, this, [this, c, buffer] {
            buffer->append(c->readAll());
            qsizetype nl;
            while ((nl = buffer->indexOf('\n')) >= 0) {
                const QByteArray line = buffer->left(nl).trimmed();
                buffer->remove(0, nl + 1);
                if (!m_silent)
                    onLine(c, line);
            }
        });
        connect(c, &QTcpSocket::disconnected, this, [this, c] {
            m_subscribed.remove(c);
            m_clients.removeAll(c);
            c->deleteLater();
        });
    }
}

void VmixSim::onLine(QTcpSocket *client, const QByteArray &line)
{
    if (line == "SUBSCRIBE TALLY") {
        m_subscribed.insert(client);
        client->write("SUBSCRIBE OK TALLY\r\n");
    } else if (line == "TALLY") {
        client->write(tallyLine());
    } else if (line == "XML") {
        const QByteArray doc = xml();
        client->write("XML " + QByteArray::number(doc.size()) + "\r\n" + doc);
    } else if (line == "VERSION") {
        client->write("VERSION OK 27.0.0.49\r\n");
    } else {
        client->write(line.split(' ').value(0) + " ER Unknown command\r\n");
    }
}

QByteArray VmixSim::tallyLine() const { return "TALLY OK " + vmix::encodeTally(m_tally) + "\r\n"; }

void VmixSim::broadcastTally()
{
    if (m_silent)
        return;
    for (QTcpSocket *c : std::as_const(m_subscribed))
        c->write(tallyLine());
}

QByteArray VmixSim::xml() const
{
    QByteArray out;
    QXmlStreamWriter w(&out);
    w.writeStartElement(u"vmix"_s);
    w.writeTextElement(u"version"_s, u"27.0.0.49"_s);
    w.writeTextElement(u"edition"_s, u"4K"_s);
    w.writeStartElement(u"inputs"_s);
    int active = 0, preview = 0;
    for (qsizetype i = 0; i < m_inputs.size(); ++i) {
        const int number = int(i) + 1;
        if (m_tally.value(i) == 1 && !active)
            active = number;
        if (m_tally.value(i) == 2 && !preview)
            preview = number;
        w.writeStartElement(u"input"_s);
        w.writeAttribute(u"key"_s, m_inputs[i].key);
        w.writeAttribute(u"number"_s, QString::number(number));
        w.writeAttribute(u"type"_s, u"Capture"_s);
        w.writeAttribute(u"title"_s, m_inputs[i].title);
        w.writeAttribute(u"shortTitle"_s, m_inputs[i].title);
        w.writeAttribute(u"state"_s, u"Running"_s);
        w.writeEmptyElement(u"overlay"_s); // nested elements the parser must skip
        w.writeAttribute(u"index"_s, u"1"_s);
        w.writeCharacters(m_inputs[i].title);
        w.writeEndElement();
    }
    w.writeEndElement();
    w.writeTextElement(u"active"_s, QString::number(active));
    w.writeTextElement(u"preview"_s, QString::number(preview));
    w.writeEndElement();
    return out;
}

// ---- OBS -------------------------------------------------------------------

ObsSim::ObsSim(QObject *parent)
    : QObject(parent),
      m_server(std::make_unique<QWebSocketServer>(u"obs-sim"_s, QWebSocketServer::NonSecureMode))
{
    connect(m_server.get(), &QWebSocketServer::newConnection, this, &ObsSim::onConnection);
    setScenes({u"Wide"_s, u"Camera 1"_s, u"Camera 2"_s});
    setItems(u"Wide"_s, {{1, u"Cam 1"_s, true, false, false}, {2, u"Cam 2"_s, true, false, false}});
    setItems(u"Camera 1"_s, {{1, u"Cam 1"_s, true, false, false}});
    setItems(u"Camera 2"_s, {{1, u"Cam 2"_s, true, false, false}});
    m_model.program = u"Wide"_s;
}

ObsSim::~ObsSim() { close(); }

bool ObsSim::listen(quint16 port, const QHostAddress &address)
{
    if (!m_server->listen(address, port))
        return false;
    m_port = m_server->serverPort();
    return true;
}

void ObsSim::close()
{
    m_server->close();
    for (const auto &c : std::as_const(m_clients))
        if (c) {
            c->disconnect(this);
            c->abort();
            c->deleteLater();
        }
    m_clients.clear();
    m_identified.clear();
}

int ObsSim::clientCount() const { return int(m_clients.size()); }

void ObsSim::setScenes(const QStringList &scenes)
{
    m_model.scenes = scenes;
    emitEvent(u"SceneListChanged"_s, {});
}

void ObsSim::setItems(const QString &scene, const QList<obs::SceneItem> &items)
{
    m_model.items.insert(scene, items);
    emitEvent(u"SceneItemListReindexed"_s, {{u"sceneName"_s, scene}});
}

void ObsSim::setProgram(const QString &scene, bool withTransition)
{
    m_model.program = scene;
    emitEvent(u"SceneTransitionStarted"_s, {{u"transitionName"_s, u"Fade"_s}});
    emitEvent(u"CurrentProgramSceneChanged"_s, {{u"sceneName"_s, scene}});
    if (!withTransition)
        endTransition();
}

void ObsSim::endTransition()
{
    emitEvent(u"SceneTransitionEnded"_s, {{u"transitionName"_s, u"Fade"_s}});
}

void ObsSim::setStudioMode(bool on)
{
    m_studio = on;
    if (on && m_model.preview.isEmpty())
        m_model.preview = m_model.program;
    emitEvent(u"StudioModeStateChanged"_s, {{u"studioModeEnabled"_s, on}});
}

void ObsSim::setPreview(const QString &scene)
{
    m_model.preview = scene;
    emitEvent(u"CurrentPreviewSceneChanged"_s, {{u"sceneName"_s, scene}});
}

void ObsSim::setItemEnabled(const QString &scene, int itemId, bool enabled)
{
    for (auto &item : m_model.items[scene])
        if (item.id == itemId)
            item.enabled = enabled;
    emitEvent(u"SceneItemEnableStateChanged"_s,
          {{u"sceneName"_s, scene}, {u"sceneItemId"_s, itemId}, {u"sceneItemEnabled"_s, enabled}});
}

void ObsSim::renameScene(const QString &from, const QString &to)
{
    const qsizetype i = m_model.scenes.indexOf(from);
    if (i < 0)
        return;
    m_model.scenes[i] = to;
    m_model.items.insert(to, m_model.items.take(from));
    for (auto &list : m_model.items)
        for (auto &item : list)
            if (item.sourceName == from)
                item.sourceName = to;
    if (m_model.program == from)
        m_model.program = to;
    if (m_model.preview == from)
        m_model.preview = to;
    emitEvent(u"SceneNameChanged"_s, {{u"oldSceneName"_s, from}, {u"sceneName"_s, to}});
}

void ObsSim::onConnection()
{
    while (m_server->hasPendingConnections()) {
        QWebSocket *c = m_server->nextPendingConnection();
        c->setParent(this);
        m_clients.append(c);
        connect(c, &QWebSocket::textMessageReceived, this, [this, c](const QString &text) { onMessage(c, text); });
        connect(c, &QWebSocket::disconnected, this, [this, c] {
            m_identified.remove(c);
            m_clients.removeAll(c);
            c->deleteLater();
        });
        QJsonObject hello{{u"obsWebSocketVersion"_s, u"5.5.0"_s}, {u"rpcVersion"_s, 1}};
        if (!m_password.isEmpty())
            hello.insert(u"authentication"_s,
                         QJsonObject{{u"challenge"_s, m_challenge}, {u"salt"_s, m_salt}});
        send(c, 0, hello);
    }
}

void ObsSim::send(QWebSocket *client, int op, const QJsonObject &d)
{
    client->sendTextMessage(
        QString::fromUtf8(QJsonDocument(QJsonObject{{u"op"_s, op}, {u"d"_s, d}}).toJson(QJsonDocument::Compact)));
}

void ObsSim::emitEvent(const QString &type, const QJsonObject &data)
{
    for (QWebSocket *c : std::as_const(m_identified))
        send(c, 5, {{u"eventType"_s, type}, {u"eventIntent"_s, 1}, {u"eventData"_s, data}});
}

void ObsSim::onMessage(QWebSocket *client, const QString &text)
{
    const auto msg = QJsonDocument::fromJson(text.toUtf8()).object();
    const int op = msg.value("op"_L1).toInt(-1);
    const auto d = msg.value("d"_L1).toObject();
    if (op == 1) {
        if (!m_password.isEmpty()
            && d.value("authentication"_L1).toString() != obs::authResponse(m_password, m_salt, m_challenge)) {
            // 4009 is an application close code Qt's enum does not list. A
            // runtime value keeps the compiler's range check quiet; Qt sends
            // it as the number it is.
            client->close(static_cast<QWebSocketProtocol::CloseCode>(m_authFailedCode), u"Authentication failed."_s);
            return;
        }
        m_identified.insert(client);
        send(client, 2, {{u"negotiatedRpcVersion"_s, 1}});
        return;
    }
    if (op != 6 || !m_identified.contains(client))
        return;
    bool ok = true;
    const QJsonObject data = respond(d.value("requestType"_L1).toString(), d.value("requestData"_L1).toObject(), ok);
    QJsonObject response{{u"requestType"_s, d.value("requestType"_L1)},
                         {u"requestId"_s, d.value("requestId"_L1)},
                         {u"requestStatus"_s, QJsonObject{{u"result"_s, ok}, {u"code"_s, ok ? 100 : 600}}}};
    if (ok)
        response.insert(u"responseData"_s, data);
    send(client, 7, response);
}

QJsonObject ObsSim::respond(const QString &type, const QJsonObject &data, bool &ok)
{
    QSet<QString> groups;
    for (const auto &list : std::as_const(m_model.items))
        for (const auto &item : list)
            if (item.isGroup)
                groups.insert(item.sourceName);

    if (type == "GetCurrentSceneTransition"_L1)
        return {{u"transitionName"_s, u"Fade"_s}, {u"transitionDuration"_s, 300}};
    if (type == "GetSceneList"_L1) {
        QJsonArray scenes;
        const qsizetype n = m_model.scenes.size();
        for (qsizetype i = n - 1; i >= 0; --i) // bottom first, like OBS
            scenes.append(QJsonObject{{u"sceneIndex"_s, int(n - 1 - i)}, {u"sceneName"_s, m_model.scenes[i]}});
        return {{u"currentProgramSceneName"_s, m_model.program},
                {u"currentPreviewSceneName"_s, m_studio ? QJsonValue(m_model.preview) : QJsonValue()},
                {u"scenes"_s, scenes}};
    }
    if (type == "GetSceneItemList"_L1 || type == "GetGroupSceneItemList"_L1) {
        const QString name = data.value("sceneName"_L1).toString();
        const bool wantGroup = type == "GetGroupSceneItemList"_L1;
        if (!m_model.items.contains(name) || groups.contains(name) != wantGroup) {
            ok = false;
            return {};
        }
        QJsonArray items;
        for (const auto &item : m_model.items.value(name))
            items.append(QJsonObject{
                {u"sceneItemId"_s, item.id},
                {u"sourceName"_s, item.sourceName},
                {u"sceneItemEnabled"_s, item.enabled},
                {u"isGroup"_s, item.isGroup ? QJsonValue(true) : QJsonValue()},
                {u"sourceType"_s, item.isScene || item.isGroup ? u"OBS_SOURCE_TYPE_SCENE"_s : u"OBS_SOURCE_TYPE_INPUT"_s},
            });
        return {{u"sceneItems"_s, items}};
    }
    ok = false;
    return {};
}

// ---- TSL ---------------------------------------------------------------------

void TslSender::setTarget(const QHostAddress &host, quint16 port, Transport transport, int version)
{
    m_host = host;
    m_port = port;
    m_transport = transport;
    m_version = version;
}

bool TslSender::connectNow(int ms)
{
    m_tcp.abort();
    m_tcp.connectToHost(m_host, m_port);
    return m_tcp.waitForConnected(ms);
}

void TslSender::disconnectNow()
{
    m_tcp.disconnectFromHost();
    if (m_tcp.state() != QAbstractSocket::UnconnectedState)
        m_tcp.waitForDisconnected(1000);
}

bool TslSender::isConnected() const { return m_tcp.state() == QAbstractSocket::ConnectedState; }

void TslSender::sendDisplay(quint16 index, const QString &text, bool program, bool preview, quint16 screen)
{
    QByteArray bytes;
    if (m_version == 3) {
        bytes = tsl::encodeV31(index, {program, preview, false, false}, text);
    } else {
        tsl::V50Message m;
        m.index = index;
        m.text = text;
        m.left = program && preview ? tsl::Amber : program ? tsl::Red : preview ? tsl::Green : tsl::Off;
        bytes = tsl::encodeV50(screen, {m});
        if (m_transport == Transport::Tcp)
            bytes = tsl::wrapV50ForTcp(bytes);
    }
    sendRaw(bytes);
}

void TslSender::sendRaw(const QByteArray &bytes)
{
    if (m_transport == Transport::Udp) {
        m_udp.writeDatagram(bytes, m_host, m_port);
    } else {
        m_tcp.write(bytes);
        m_tcp.flush();
    }
}

} // namespace adv::sim
