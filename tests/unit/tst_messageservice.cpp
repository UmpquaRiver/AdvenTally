// SPDX-License-Identifier: GPL-3.0-or-later
#include "comms/messageservice.h"

#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace adv;
using namespace Qt::StringLiterals;

class TestMessageService : public QObject {
    Q_OBJECT

private slots:
    void normalizesText()
    {
        QCOMPARE(MessageService::normalizeText(u"  hi  "_s), u"hi"_s);
        QCOMPARE(MessageService::normalizeText(QString(250, u'x')).size(), 200);
        // A surrogate pair straddling the limit is dropped, not split.
        const QString emoji = QString(199, u'x') + u"\U0001F600"_s;
        const QString t = MessageService::normalizeText(emoji);
        QCOMPARE(t.size(), 199);
        QVERIFY(!t.back().isHighSurrogate());
    }

    void controllerMessages()
    {
        MessageService chat;
        chat.setClock([] { return qint64(1000); });
        QSignalSpy changed(&chat, &MessageService::changed);

        QCOMPARE(chat.sendFromController(std::nullopt, u"   "_s).size(), 0);
        QCOMPARE(changed.size(), 0);

        const auto all = chat.sendFromController(std::nullopt, u"standby"_s);
        QCOMPARE(all.size(), 1);
        const auto some = chat.sendFromController(QList<int>{2, 3, 2}, u"pan left"_s);
        QCOMPARE(some.size(), 2); // one per distinct station

        const QJsonArray wire = chat.toJson();
        QCOMPARE(wire.size(), 3);
        const QJsonObject first = wire.at(0).toObject();
        QCOMPARE(first.value("camera"_L1).toString(), u"all"_s);
        QCOMPARE(first.value("from"_L1).toString(), u"controller"_s);
        QVERIFY(first.value("operatorCamera"_L1).isNull());
        QCOMPARE(first.value("createdAt"_L1).toInteger(), 1000);
        QCOMPARE(wire.at(1).toObject().value("camera"_L1).toInt(), 2);
        QCOMPARE(wire.at(2).toObject().value("camera"_L1).toInt(), 3);
    }

    void operatorRulesAndAcks()
    {
        MessageService chat;
        chat.setCommsStations({2, 3});
        QVERIFY(!chat.sendFromOperator(1, u"no comms"_s));
        QVERIFY(!chat.sendFromOperator(2, u" "_s));
        QVERIFY(chat.sendFromOperator(2, u"battery"_s));
        const qint64 opId = chat.messages().last().id;

        const qint64 toThree = chat.sendFromController(QList<int>{3}, u"go"_s).first();
        const qint64 toAll = chat.sendFromController(std::nullopt, u"all"_s).first();

        QVERIFY(!chat.acknowledge(toThree, 2)); // not the target
        QVERIFY(chat.acknowledge(toThree, 3));
        QVERIFY(!chat.acknowledge(toThree, 3)); // once
        QVERIFY(chat.acknowledge(toAll, 2));
        QVERIFY(!chat.acknowledge(toAll, 1));   // no comms
        QVERIFY(!chat.acknowledge(opId, 3));    // operator messages cannot be acked
        QVERIFY(!chat.acknowledge(9999, 3));
        QCOMPARE(chat.messages().last().ackedBy, QList<int>{2});
    }

    void keepsOnlyTheNewest()
    {
        MessageService chat;
        for (int i = 0; i < kChatMaxMessages + 5; ++i)
            chat.sendFromController(std::nullopt, QString::number(i));
        QCOMPARE(chat.messages().size(), kChatMaxMessages);
        QCOMPARE(chat.messages().first().text, u"5"_s);
    }

    void persistsAcrossRestart()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"chat.json"_s);
        qint64 lastId = 0;
        {
            MessageService chat(path);
            chat.setCommsStations({2});
            chat.sendFromController(std::nullopt, u"one"_s);
            lastId = chat.sendFromController(QList<int>{2}, u"two"_s).first();
            chat.acknowledge(lastId, 2);
        } // destructor flushes
        MessageService chat(path);
        QCOMPARE(chat.messages().size(), 2);
        QCOMPARE(chat.messages().last().ackedBy, QList<int>{2});
        QCOMPARE(chat.messages().last().target, std::optional<int>(2));
        // ids keep increasing after a restart
        QVERIFY(chat.sendFromController(std::nullopt, u"three"_s).first() > lastId);

        chat.clear();
        chat.sendFromController(std::nullopt, u"four"_s);
        chat.flush();
        MessageService again(path);
        QCOMPARE(again.messages().size(), 1);
        QVERIFY(again.messages().first().id > lastId + 1);
    }
};

QTEST_GUILESS_MAIN(TestMessageService)
#include "tst_messageservice.moc"
