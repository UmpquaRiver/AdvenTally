// SPDX-License-Identifier: GPL-3.0-or-later
#include "tally/tallyengine.h"

#include <QTest>

using namespace adv;
using namespace Qt::StringLiterals;

namespace {

Station station(int number, QList<Binding> bindings, QString name = {})
{
    Station s;
    s.id = QUuid::createUuid();
    s.number = number;
    s.name = std::move(name);
    s.bindings = std::move(bindings);
    return s;
}

SourceState connected(const QString &id, QList<SourceInput> inputs = {})
{
    SourceState s;
    s.config.id = id;
    s.status = SourceStatus::Connected;
    s.inputs = std::move(inputs);
    return s;
}

TallyState stateOf(const TallyView &v, int number)
{
    for (const auto &s : v.stations)
        if (s.number == number)
            return s.state;
    return TallyState::Off;
}

} // namespace

class TestTallyEngine : public QObject {
    Q_OBJECT

private slots:
    void followsProgramAndPreview()
    {
        AppConfig cfg;
        cfg.stations = {station(1, {{u"a"_s, u"1"_s}}), station(2, {{u"a"_s, u"2"_s}}), station(3, {{u"a"_s, u"3"_s}})};
        QHash<QString, SourceState> src{{u"a"_s, connected(u"a"_s)}};
        src[u"a"_s].tally.byInput[u"1"_s].program = true;
        src[u"a"_s].tally.byInput[u"2"_s].preview = true;

        const auto v = computeTally(cfg, src);
        QCOMPARE(stateOf(v, 1), TallyState::Program);
        QCOMPARE(stateOf(v, 2), TallyState::Preview);
        QCOMPARE(stateOf(v, 3), TallyState::Off);
        QVERIFY(!v.inTransition);
    }

    void disconnectedSourceMeansUnknown()
    {
        AppConfig cfg;
        cfg.stations = {station(1, {{u"a"_s, u"1"_s}}), station(2, {})};
        QHash<QString, SourceState> src{{u"a"_s, connected(u"a"_s)}};
        src[u"a"_s].tally.byInput[u"1"_s].program = true;
        src[u"a"_s].tally.inTransition = true;
        src[u"a"_s].status = SourceStatus::Connecting; // stale tally must be ignored

        const auto v = computeTally(cfg, src);
        QCOMPARE(stateOf(v, 1), TallyState::Unknown);
        QCOMPARE(stateOf(v, 2), TallyState::Off); // follows nothing
        QVERIFY(!v.inTransition);

        // A binding to a source that no longer exists is unknown too.
        QCOMPARE(stateOf(computeTally(cfg, {}), 1), TallyState::Unknown);
    }

    void multipleBindingsProgramWins()
    {
        AppConfig cfg;
        cfg.stations = {station(1, {{u"a"_s, u"1"_s}, {u"b"_s, u"scene"_s}})};
        QHash<QString, SourceState> src{{u"a"_s, connected(u"a"_s)}, {u"b"_s, connected(u"b"_s)}};
        src[u"a"_s].tally.byInput[u"1"_s].preview = true;
        src[u"b"_s].tally.byInput[u"scene"_s].program = true;
        QCOMPARE(stateOf(computeTally(cfg, src), 1), TallyState::Program);

        // One source down, the other still says preview: preview, not unknown.
        src[u"b"_s].status = SourceStatus::Connecting;
        QCOMPARE(stateOf(computeTally(cfg, src), 1), TallyState::Preview);
    }

    void names()
    {
        AppConfig cfg;
        cfg.lastKnownInputs.insert(u"a"_s, {{u"2"_s, u"Cached"_s, u"C"_s}});
        const Station overridden = station(1, {{u"a"_s, u"1"_s}}, u"Jib"_s);
        const Station live = station(1, {{u"a"_s, u"1"_s}});
        const Station cached = station(2, {{u"a"_s, u"2"_s}});
        const Station unknown = station(9, {{u"a"_s, u"9"_s}});

        QHash<QString, SourceState> src{{u"a"_s, connected(u"a"_s, {{u"1"_s, u"Camera 1"_s, u"CAM1"_s}})}};
        QCOMPARE(effectiveStationName(overridden, cfg, src), u"Jib"_s);
        QCOMPARE(effectiveStationName(live, cfg, src), u"Camera 1"_s);
        QCOMPARE(effectiveStationName(cached, cfg, src), u"Cached"_s);
        QCOMPARE(effectiveStationName(unknown, cfg, src), u"Camera 9"_s);
    }
};

QTEST_GUILESS_MAIN(TestTallyEngine)
#include "tst_tallyengine.moc"
