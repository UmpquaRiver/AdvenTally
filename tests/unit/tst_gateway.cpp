// SPDX-License-Identifier: GPL-3.0-or-later
#include "net/gateway.h"

#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTest>
#include <QWebSocket>

using namespace adv;
using namespace Qt::StringLiterals;

namespace {

/** A WebSocket client that records every JSON message. */
struct Remote {
    QWebSocket ws;
    QList<QJsonObject> messages;

    explicit Remote(quint16 port)
    {
        // Local only. On Windows a system proxy lookup (WPAD) can stall for seconds.
        ws.setProxy(QNetworkProxy::NoProxy);
        QObject::connect(&ws, &QWebSocket::textMessageReceived, &ws, [this](const QString &t) {
            messages.append(QJsonDocument::fromJson(t.toUtf8()).object());
        });
        ws.open(QUrl(u"ws://127.0.0.1:%1/"_s.arg(port)));
    }
    int count(const QString &type) const
    {
        return int(std::count_if(messages.begin(), messages.end(),
                                 [&](const QJsonObject &m) { return m.value("type"_L1).toString() == type; }));
    }
    void send(const QJsonObject &o) { ws.sendTextMessage(QString::fromUtf8(QJsonDocument(o).toJson())); }
};

} // namespace

class TestGateway : public QObject {
    Q_OBJECT

    std::unique_ptr<Gateway> m_gw;
    quint16 m_port = 0;

    int httpStatus(const QString &path, QByteArray *contentType = nullptr)
    {
        QNetworkAccessManager nam;
        nam.setProxy(QNetworkProxy::NoProxy);
        std::unique_ptr<QNetworkReply> reply(nam.get(QNetworkRequest(QUrl(u"http://127.0.0.1:%1%2"_s.arg(m_port).arg(path)))));
        QSignalSpy done(reply.get(), &QNetworkReply::finished);
        if (!done.wait(5000))
            return -1;
        if (contentType)
            *contentType = reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
        return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    }

private slots:
    void init()
    {
        m_gw = std::make_unique<Gateway>();
        QString error;
        QVERIFY2(m_gw->listen(QHostAddress::LocalHost, 0, &error), qPrintable(error));
        m_port = m_gw->port();
        QVERIFY(m_port != 0);
        m_gw->setStatus({{"type"_L1, u"status"_s}, {"cameras"_L1, QJsonArray()}});
        m_gw->setTally({{"type"_L1, u"tally"_s}, {"cameras"_L1, QJsonArray()}, {"transition"_L1, false}});
    }
    void cleanup() { m_gw.reset(); }

    void servesTheRemoteAndNothingElse()
    {
        QByteArray type;
        QCOMPARE(httpStatus(u"/"_s, &type), 200);
        QVERIFY(type.startsWith("text/html"));
        QCOMPARE(httpStatus(u"/tally.js"_s, &type), 200);
        QVERIFY(type.startsWith("text/javascript"));
        QCOMPARE(httpStatus(u"/admin"_s), 404);
        QCOMPARE(httpStatus(u"/../CMakeLists.txt"_s), 404);
        QCOMPARE(httpStatus(u"/icons"_s), 404);
    }

    void connectSequenceAndBroadcasts()
    {
        Remote r(m_port);
        QTRY_COMPARE(r.messages.size(), 2);
        QCOMPARE(r.messages[0].value("type"_L1).toString(), u"status"_s);
        QVERIFY(r.messages[0].value("chat"_L1).isArray());
        QCOMPARE(r.messages[1].value("type"_L1).toString(), u"tally"_s);

        // Duplicate tally is suppressed; a change is broadcast.
        m_gw->setTally({{"type"_L1, u"tally"_s}, {"cameras"_L1, QJsonArray()}, {"transition"_L1, false}});
        m_gw->setTally({{"type"_L1, u"tally"_s}, {"cameras"_L1, QJsonArray()}, {"transition"_L1, true}});
        QTRY_COMPARE(r.count(u"tally"_s), 2);
        QTest::qWait(100);
        QCOMPARE(r.count(u"tally"_s), 2);

        // Chat is broadcast and included in later status messages.
        m_gw->setChat(QJsonArray{QJsonObject{{"id"_L1, 1}}});
        QTRY_COMPARE(r.count(u"chat"_s), 1);
        Remote late(m_port);
        QTRY_COMPARE(late.messages.size(), 2);
        QCOMPARE(late.messages[0].value("chat"_L1).toArray().size(), 1);
    }

    void operatorMessagesOnly()
    {
        QSignalSpy chat(m_gw.get(), &Gateway::operatorChat);
        QSignalSpy acks(m_gw.get(), &Gateway::operatorAck);
        Remote r(m_port);
        QTRY_COMPARE(r.messages.size(), 2);
        r.ws.sendTextMessage(u"not json"_s);
        r.send({{"type"_L1, u"sendChat"_s}, {"from"_L1, u"controller"_s}, {"camera"_L1, u"all"_s}, {"text"_L1, u"spoof"_s}});
        r.send({{"type"_L1, u"sendChat"_s}, {"text"_L1, u"no from"_s}, {"operatorCamera"_L1, 2}});
        r.send({{"type"_L1, u"sendChat"_s}, {"from"_L1, u"operator"_s}, {"operatorCamera"_L1, u"3"_s}, {"text"_L1, u"hi"_s}});
        r.send({{"type"_L1, u"ackMessage"_s}, {"id"_L1, 7}, {"operatorCamera"_L1, 3}});
        r.send({{"type"_L1, u"ackMessage"_s}, {"id"_L1, 1.5}, {"operatorCamera"_L1, 3}});
        QTRY_COMPARE(acks.size(), 1);
        QCOMPARE(chat.size(), 1);
        QCOMPARE(chat.first().at(0).toInt(), 3);
        QCOMPARE(chat.first().at(1).toString(), u"hi"_s);
        QCOMPARE(acks.first().at(0).toLongLong(), 7);
    }

    void v2HelloHeartbeatAndPresence()
    {
        QSignalSpy clients(m_gw.get(), &Gateway::clientsChanged);
        Remote v1(m_port);
        Remote v2(m_port);
        QTRY_COMPARE(v2.messages.size(), 2);
        v2.send({{"v"_L1, 2}, {"type"_L1, u"hello"_s}, {"clientId"_L1, u"abc"_s}, {"stationNumber"_L1, 3}});
        QTRY_VERIFY(v2.count(u"hb"_s) >= 2); // immediate + periodic
        QCOMPARE(v1.count(u"hb"_s), 0);       // v1 clients never see v2 messages

        v2.send({{"v"_L1, 2}, {"type"_L1, u"audio.ready"_s}, {"ready"_L1, true}});
        // The two sockets may be accepted in either order: find the v2 one by id.
        auto findV2 = [this]() -> std::optional<ClientInfo> {
            for (const auto &c : m_gw->clients())
                if (c.clientId == u"abc"_s)
                    return c;
            return std::nullopt;
        };
        QTRY_VERIFY(findV2() && findV2()->audioReady);
        QCOMPARE(m_gw->clients().size(), 2);
        const ClientInfo info = *findV2();
        QVERIFY(info.v2);
        QCOMPARE(info.clientId, u"abc"_s);
        QCOMPARE(info.stationNumber, std::optional<int>(3));
        QCOMPARE(info.address, u"127.0.0.1"_s);

        v2.ws.close();
        QTRY_COMPARE(m_gw->clients().size(), 1);
    }

    void adminAssignsAndKicks()
    {
        Remote v1(m_port);
        Remote v2(m_port);
        QTRY_COMPARE(v2.messages.size(), 2);
        QTRY_COMPARE(v1.messages.size(), 2);
        v2.send({{"v"_L1, 2}, {"type"_L1, u"hello"_s}, {"clientId"_L1, u"phone"_s}});
        auto idOf = [this](bool v2Client) {
            for (const auto &c : m_gw->clients())
                if (c.v2 == v2Client)
                    return c.connectionId;
            return 0;
        };
        QTRY_VERIFY(idOf(true) != 0);
        const int v1Id = idOf(false);
        const int v2Id = idOf(true);

        QVERIFY(!m_gw->assignStation(v1Id, 2)); // v1 remotes cannot be assigned
        QVERIFY(m_gw->assignStation(v2Id, 4));
        QTRY_COMPARE(v2.count(u"station.assign"_s), 1);
        QVERIFY(m_gw->assignStation(v2Id, std::nullopt));
        QTRY_COMPARE(v2.count(u"station.assign"_s), 2);
        QVERIFY(v2.messages.last().value("stationNumber"_L1).isNull());

        QSignalSpy closed(&v2.ws, &QWebSocket::disconnected);
        QVERIFY(m_gw->disconnectClient(v2Id));
        QCOMPARE(m_gw->clients().size(), 1); // gone at once
        QVERIFY(closed.wait(5000));
        QCOMPARE(v2.count(u"kicked"_s), 1);
        QVERIFY(!m_gw->disconnectClient(v2Id));

        QSignalSpy v1Closed(&v1.ws, &QWebSocket::disconnected);
        QVERIFY(m_gw->disconnectClient(v1Id));
        QVERIFY(v1Closed.wait(5000));
        QCOMPARE(v1.count(u"kicked"_s), 0);
        QVERIFY(m_gw->clients().isEmpty());
    }

    void reportsRoundTripTime()
    {
        Remote r(m_port);
        QTRY_COMPARE(r.messages.size(), 2);
        QCOMPARE(m_gw->clients().value(0).rttMs, -1);
        QTRY_VERIFY_WITH_TIMEOUT(m_gw->clients().value(0).rttMs >= 0, Gateway::kPingMs + 3000);
    }

    void movesToAnotherPortKeepingRemotes()
    {
        Remote r(m_port);
        QTRY_COMPARE(r.messages.size(), 2);
        QVERIFY(m_gw->listen(QHostAddress::LocalHost, 0));
        const quint16 newPort = m_gw->port();
        QVERIFY(newPort != m_port);

        // The old connection survives and still gets broadcasts.
        m_gw->setChat(QJsonArray{QJsonObject{{"id"_L1, 9}}});
        QTRY_COMPARE(r.count(u"chat"_s), 1);
        // The old port is released (bind it, rather than connect to it: on
        // macOS a probe can get the freed port as its own source port and
        // connect to itself). New remotes use the new port.
        QTcpServer reuse;
        QVERIFY2(reuse.listen(QHostAddress::LocalHost, m_port), qPrintable(reuse.errorString()));
        reuse.close();
        m_port = newPort;
        Remote late(newPort);
        QTRY_COMPARE(late.messages.size(), 2);
        QCOMPARE(httpStatus(u"/"_s), 200);
    }

    void rateLimited()
    {
        QSignalSpy chat(m_gw.get(), &Gateway::operatorChat);
        Remote r(m_port);
        QTRY_COMPARE(r.messages.size(), 2);
        for (int i = 0; i < 200; ++i)
            r.send({{"type"_L1, u"sendChat"_s}, {"from"_L1, u"operator"_s}, {"operatorCamera"_L1, 2}, {"text"_L1, QString::number(i)}});
        QTest::qWait(300);
        QVERIFY2(chat.size() < 100, qPrintable(QString::number(chat.size())));
        QVERIFY(chat.size() >= int(Gateway::kRateBurst));
    }
};

QTEST_GUILESS_MAIN(TestGateway)
#include "tst_gateway.moc"
