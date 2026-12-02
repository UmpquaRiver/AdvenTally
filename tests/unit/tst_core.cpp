// SPDX-License-Identifier: GPL-3.0-or-later
//
// Core commands the admin UI uses: editing stations and sources, moving the
// web port. Runs a real core (simulator sources, gateway on 127.0.0.1).
#include "core.h"

#include <QSignalSpy>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>

using namespace adv;
using namespace Qt::StringLiterals;

namespace {

SourceConfig sim(const QString &id)
{
    SourceConfig c;
    c.id = id;
    c.type = u"sim"_s;
    c.name = id;
    c.params = {{u"inputs"_s, 4}};
    return c;
}

Station station(int number, QList<Binding> bindings = {})
{
    Station s;
    s.number = number;
    s.bindings = std::move(bindings);
    return s;
}

} // namespace

class TestCore : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;
    std::unique_ptr<Core> m_core;

    void startCore()
    {
        Core::Options o;
        o.configPath = m_dir.filePath(u"config.json"_s);
        o.listenAddress = QHostAddress::LocalHost;
        o.port = 0;
        m_core = std::make_unique<Core>(o);
        QString error;
        QVERIFY2(m_core->start(&error), qPrintable(error));
    }

private slots:
    void init()
    {
        QVERIFY(m_dir.isValid());
        QFile::remove(m_dir.filePath(u"config.json"_s));
        startCore();
        m_core->setSources({sim(u"a"_s)});
        // First-time setup seeds stations from the simulator's inputs; start empty.
        QTRY_VERIFY(!m_core->config().stations.isEmpty());
        m_core->setStations({});
    }
    void cleanup() { m_core.reset(); }

    void stationsAreAddedEditedAndRemoved()
    {
        QSignalSpy failed(m_core.get(), &Core::commandFailed);
        Station s = station(3, {{u"a"_s, u"3"_s}});
        s.name = u"  Jib  "_s;
        s.color = u"#AABBCC"_s;
        m_core->upsertStation(s);
        QCOMPARE(m_core->config().stations.size(), 1);
        const Station saved = m_core->config().stations.first();
        QVERIFY(!saved.id.isNull());
        QCOMPARE(saved.name, u"Jib"_s);
        QCOMPARE(saved.color, u"#aabbcc"_s);

        // Another station may not take number 3...
        m_core->upsertStation(station(3));
        QCOMPARE(failed.size(), 1);
        QCOMPARE(m_core->config().stations.size(), 1);
        // ...but the same station may change its number, name and colour.
        Station edited = saved;
        edited.number = 7;
        edited.color = u"red"_s; // not #rrggbb: back to default
        m_core->upsertStation(edited);
        QCOMPARE(failed.size(), 1);
        QCOMPARE(m_core->config().stations.size(), 1);
        QCOMPARE(m_core->config().stations.first().number, 7);
        QCOMPARE(m_core->config().stations.first().id, saved.id);
        QVERIFY(m_core->config().stations.first().color.isEmpty());

        m_core->upsertStation(station(100));
        QCOMPARE(failed.size(), 2);

        m_core->upsertStation(station(1));
        QCOMPARE(m_core->config().stations.first().number, 1); // kept sorted
        m_core->removeStation(saved.id);
        QCOMPARE(m_core->config().stations.size(), 1);
        QCOMPARE(m_core->config().stations.first().number, 1);
    }

    void stationTallyFollowsItsBinding()
    {
        m_core->upsertStation(station(5, {{u"a"_s, u"1"_s}}));
        QTRY_COMPARE(m_core->snapshot().tally.stations.value(0).state, TallyState::Program);
        QCOMPARE(m_core->snapshot().config.stations.size(), 1);
    }

    void sourcesGetIdsAndTakeTheirBindingsWithThem()
    {
        // With no stations, the first inputs reported would seed new ones.
        m_core->upsertStation(station(50));
        SourceConfig added;
        added.type = u"sim"_s;
        m_core->upsertSource(added);
        m_core->upsertSource(added);
        QCOMPARE(m_core->config().sources.size(), 3);
        QCOMPARE(m_core->config().sources.at(1).id, u"sim-1"_s);
        QCOMPARE(m_core->config().sources.at(2).id, u"sim-2"_s);
        QCOMPARE(m_core->config().sources.at(2).name, u"sim-2"_s);

        // Editing keeps the id and the name when none is given.
        SourceConfig edit = m_core->config().sources.at(1);
        edit.name.clear();
        edit.enabled = false;
        m_core->upsertSource(edit);
        QCOMPARE(m_core->config().sources.at(1).name, u"sim-1"_s);
        QVERIFY(!m_core->config().sources.at(1).enabled);

        m_core->upsertStation(station(1, {{u"a"_s, u"1"_s}, {u"sim-2"_s, u"1"_s}}));
        QTRY_VERIFY(m_core->config().lastKnownInputs.contains(u"sim-2"_s));
        m_core->removeSource(u"sim-2"_s);
        QCOMPARE(m_core->config().sources.size(), 2);
        QCOMPARE(m_core->config().stations.size(), 2);
        QCOMPARE(m_core->config().stations.first().bindings, (QList<Binding>{{u"a"_s, u"1"_s}}));
        QVERIFY(!m_core->config().lastKnownInputs.contains(u"sim-2"_s));

        QSignalSpy failed(m_core.get(), &Core::commandFailed);
        m_core->upsertSource(SourceConfig{});
        QCOMPARE(failed.size(), 1);
    }

    void webPortMovesAndSurvivesARestart()
    {
        QSignalSpy failed(m_core.get(), &Core::commandFailed);

        // A port someone else holds is refused; the old port keeps serving.
        QTcpServer busy;
        QVERIFY(busy.listen(QHostAddress::LocalHost, 0));
        const quint16 before = m_core->webPort();
        m_core->setWebPort(busy.serverPort());
        QCOMPARE(failed.size(), 1);
        QCOMPARE(m_core->webPort(), before);

        QTcpServer probe;
        QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
        const quint16 free = probe.serverPort();
        probe.close();
        m_core->setWebPort(free);
        QCOMPARE(failed.size(), 1);
        QCOMPARE(m_core->webPort(), free);
        QCOMPARE(m_core->config().webPort, free);

        m_core.reset(); // flushes config.json
        Core::Options o;
        o.configPath = m_dir.filePath(u"config.json"_s);
        o.listenAddress = QHostAddress::LocalHost;
        Core again(o);
        QVERIFY(again.start());
        QCOMPARE(again.webPort(), free);
    }
};

QTEST_GUILESS_MAIN(TestCore)
#include "tst_core.moc"
