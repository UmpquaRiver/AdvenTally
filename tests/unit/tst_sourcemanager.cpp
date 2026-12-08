// SPDX-License-Identifier: GPL-3.0-or-later
//
// SourceManager with real adapter threads: the simulator adapter, config
// changes, and the watchdog restarting a hung adapter.
#include "sources/simadapter.h"
#include "sources/sourcemanager.h"

#include <QPointer>
#include <QSignalSpy>
#include <QTest>
#include <QThread>

#include <atomic>

using namespace adv;
using namespace Qt::StringLiterals;

namespace {

SourceConfig sim(const QString &id, int inputs = 4)
{
    SourceConfig c;
    c.id = id;
    c.type = u"sim"_s;
    c.name = id;
    c.params = {{u"inputs"_s, inputs}};
    return c;
}

/** Blocks its thread on the first start, like a driver stuck in a syscall. */
class HangingAdapter final : public SourceAdapter {
public:
    static inline std::atomic<int> starts{0};
    SourceCaps caps() const override { return {}; }

protected:
    void doStart(const QVariantMap &) override
    {
        if (starts.fetch_add(1) == 0) {
            QThread::sleep(std::chrono::seconds(SourceManager::kUnresponsiveMs / 1000 + 3));
            return;
        }
        emit statusChanged(SourceStatus::Connected, u"recovered"_s);
    }
    void doStop() override {}
};

} // namespace

class TestSourceManager : public QObject {
    Q_OBJECT

private slots:
    void simulatorRunsOnItsOwnThread()
    {
        SourceManager mgr;
        mgr.setSources({sim(u"s"_s)});
        QTRY_COMPARE(mgr.states().value(u"s"_s).status, SourceStatus::Connected);
        const SourceState st = mgr.states().value(u"s"_s);
        QCOMPARE(st.inputs.size(), 4);
        QVERIFY(st.tally.byInput.value(u"1"_s).program);
        QVERIFY(st.tally.byInput.value(u"2"_s).preview);

        auto *adapter = mgr.adapter(u"s"_s);
        QVERIFY(adapter);
        QVERIFY(adapter->thread() != QThread::currentThread());

        QMetaObject::invokeMethod(adapter, "cut", Qt::QueuedConnection);
        QTRY_VERIFY(mgr.states().value(u"s"_s).tally.byInput.value(u"2"_s).program);

        QMetaObject::invokeMethod(adapter, "renameInput", Qt::QueuedConnection,
                                  Q_ARG(QString, u"3"_s), Q_ARG(QString, u"Jib"_s));
        QTRY_COMPARE(mgr.states().value(u"s"_s).inputs.at(2).longName, u"Jib"_s);

        QMetaObject::invokeMethod(adapter, "setOnline", Qt::QueuedConnection, Q_ARG(bool, false));
        QTRY_COMPARE(mgr.states().value(u"s"_s).status, SourceStatus::Connecting);
        QVERIFY(mgr.states().value(u"s"_s).tally.byInput.isEmpty()); // no stale tally
    }

    void followsConfigChanges()
    {
        SourceManager mgr;
        QSignalSpy changed(&mgr, &SourceManager::sourceChanged);
        mgr.setSources({sim(u"a"_s), sim(u"b"_s)});
        QTRY_COMPARE(mgr.states().value(u"b"_s).status, SourceStatus::Connected);

        // Changing a source restarts only that one.
        auto *a = mgr.adapter(u"a"_s);
        mgr.setSources({sim(u"a"_s), sim(u"b"_s, 6)});
        QCOMPARE(mgr.adapter(u"a"_s), a);
        QTRY_COMPARE(mgr.states().value(u"b"_s).inputs.size(), 6);

        // Disabling stops it; removing forgets it.
        SourceConfig off = sim(u"a"_s);
        off.enabled = false;
        mgr.setSources({off});
        QCOMPARE(mgr.states().value(u"a"_s).status, SourceStatus::Disabled);
        QVERIFY(!mgr.adapter(u"a"_s));
        QVERIFY(!mgr.states().contains(u"b"_s));

        SourceConfig bogus = sim(u"x"_s);
        bogus.type = u"no-such-type"_s;
        mgr.setSources({bogus});
        QCOMPARE(mgr.states().value(u"x"_s).status, SourceStatus::Failed);
    }

    void reconnectsOneSource()
    {
        SourceManager mgr;
        mgr.setSources({sim(u"a"_s), sim(u"b"_s)});
        QTRY_COMPARE(mgr.states().value(u"a"_s).status, SourceStatus::Connected);
        QTRY_COMPARE(mgr.states().value(u"b"_s).status, SourceStatus::Connected);
        const QPointer<SourceAdapter> a = mgr.adapter(u"a"_s);
        auto *b = mgr.adapter(u"b"_s);

        mgr.restart(u"a"_s);
        // A fresh adapter (the old one may be gone already, and the new one
        // can then reuse its address)...
        QVERIFY(mgr.adapter(u"a"_s));
        QVERIFY(a.isNull() || mgr.adapter(u"a"_s) != a.data());
        QCOMPARE(mgr.adapter(u"b"_s), b);  // ...and the other one untouched
        QTRY_COMPARE(mgr.states().value(u"a"_s).status, SourceStatus::Connected);

        mgr.restart(u"nope"_s); // unknown: nothing happens
        SourceConfig off = sim(u"b"_s);
        off.enabled = false;
        mgr.setSources({sim(u"a"_s), off});
        mgr.restart(u"b"_s); // disabled: stays off
        QVERIFY(!mgr.adapter(u"b"_s));
        QCOMPARE(mgr.states().value(u"b"_s).status, SourceStatus::Disabled);
    }

    void watchdogRestartsAHungAdapter()
    {
        HangingAdapter::starts = 0;
        SourceManager mgr;
        mgr.setFactory([](const QString &) { return std::make_unique<HangingAdapter>(); });
        mgr.setSources({sim(u"h"_s)});
        QCOMPARE(mgr.states().value(u"h"_s).status, SourceStatus::Connecting);
        QTRY_COMPARE_WITH_TIMEOUT(HangingAdapter::starts.load(), 2, SourceManager::kUnresponsiveMs + 3000);
        QTRY_COMPARE(mgr.states().value(u"h"_s).status, SourceStatus::Connected);
        QCOMPARE(mgr.states().value(u"h"_s).detail, u"recovered"_s);
    }
};

QTEST_GUILESS_MAIN(TestSourceManager)
#include "tst_sourcemanager.moc"
