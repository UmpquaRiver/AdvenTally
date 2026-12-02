// SPDX-License-Identifier: GPL-3.0-or-later
//
// Adapter conformance: every source type is driven through the same story
// against an in-process simulator (connect, report inputs, full tally
// snapshots, a change, an outage, recovery, stop), then type-specific cases.
#include "simulators.h"

#include "sources/obsadapter.h"
#include "sources/simadapter.h"
#include "sources/sourcetypes.h"
#include "sources/tsladapter.h"
#include "sources/vmixadapter.h"

#include <QTest>

using namespace adv;
using namespace Qt::StringLiterals;

namespace {

/** Keeps what an adapter last reported. */
class Recorder : public QObject {
public:
    explicit Recorder(SourceAdapter *a)
    {
        connect(a, &SourceAdapter::statusChanged, this, [this](SourceStatus s, const QString &d) {
            status = s;
            detail = d;
            ++signals_;
        });
        connect(a, &SourceAdapter::inputsChanged, this, [this](const QList<SourceInput> &in) {
            inputs = in;
            ++signals_;
        });
        connect(a, &SourceAdapter::tallyChanged, this, [this](const SourceTally &t) {
            tally = t;
            ++signals_;
        });
    }
    [[nodiscard]] const SourceInput *input(const QString &key) const
    {
        for (const auto &i : inputs)
            if (i.key == key)
                return &i;
        return nullptr;
    }
    [[nodiscard]] bool program(const QString &key) const { return tally.byInput.value(key).program; }
    [[nodiscard]] bool preview(const QString &key) const { return tally.byInput.value(key).preview; }
    /** Among `keys`, only `pgm` is on program and only `pvw` on preview. */
    [[nodiscard]] bool exactly(const QStringList &keys, const QString &pgm, const QString &pvw) const
    {
        for (const auto &k : keys)
            if (program(k) != (k == pgm) || preview(k) != (k == pvw))
                return false;
        return true;
    }

    SourceStatus status = SourceStatus::Disabled;
    QString detail;
    QList<SourceInput> inputs;
    SourceTally tally;
    int signals_ = 0;
};

quint16 freeUdpPort()
{
    QUdpSocket s;
    s.bind(QHostAddress::LocalHost, 0);
    return s.localPort();
}

quint16 freeTcpPort()
{
    QTcpServer s;
    s.listen(QHostAddress::LocalHost, 0);
    return s.serverPort();
}

/** Drives one source type for the conformance story. Cameras are 1..3. */
class Harness {
public:
    virtual ~Harness() = default;
    virtual std::unique_ptr<SourceAdapter> create() = 0;
    virtual QVariantMap params() = 0;
    virtual void prime() {}
    virtual void show(int program, int preview) = 0;
    virtual QString key(int cam) = 0;
    virtual QString name(int cam) { return u"Camera %1"_s.arg(cam); }
    virtual void breakConnection() = 0;
    virtual void restore() = 0;
};

class SimHarness : public Harness {
public:
    std::unique_ptr<SourceAdapter> create() override
    {
        auto a = std::make_unique<SimAdapter>();
        m_adapter = a.get();
        return a;
    }
    QVariantMap params() override { return {{u"inputs"_s, 3}}; }
    void show(int program, int preview) override
    {
        m_adapter->setProgram(program ? QString::number(program) : QString());
        m_adapter->setPreview(preview ? QString::number(preview) : QString());
    }
    QString key(int cam) override { return QString::number(cam); }
    void breakConnection() override { m_adapter->setOnline(false); }
    void restore() override { m_adapter->setOnline(true); }

private:
    SimAdapter *m_adapter = nullptr;
};

class VmixHarness : public Harness {
public:
    VmixHarness() { QVERIFY(sim.listen()); }
    std::unique_ptr<SourceAdapter> create() override
    {
        auto a = std::make_unique<VmixAdapter>();
        a->setTiming({.heartbeatMs = 150, .deadAfterMs = 1000, .xmlRefreshMs = 300, .retryMs = 150, .maxRetryMs = 600});
        return a;
    }
    QVariantMap params() override { return {{u"host"_s, u"127.0.0.1"_s}, {u"port"_s, sim.port()}}; }
    void show(int program, int preview) override { sim.setTally(program, preview); }
    QString key(int cam) override { return sim.keyOf(cam); }
    void breakConnection() override { sim.setSilent(true); } // a hung vMix: the heartbeat must notice
    void restore() override { sim.setSilent(false); }

    sim::VmixSim sim;
};

class ObsHarness : public Harness {
public:
    ObsHarness()
    {
        sim.setScenes({u"Camera 1"_s, u"Camera 2"_s, u"Camera 3"_s});
        for (int i = 1; i <= 3; ++i)
            sim.setItems(u"Camera %1"_s.arg(i), {{1, u"Cam %1"_s.arg(i), true, false, false}});
        sim.setProgram(u"Camera 1"_s);
        sim.setStudioMode(true);
        sim.setPreview(u"Camera 2"_s);
        QVERIFY(sim.listen());
        m_port = sim.port();
    }
    std::unique_ptr<SourceAdapter> create() override
    {
        auto a = std::make_unique<ObsAdapter>();
        a->setTiming({.pingMs = 150, .deadAfterMs = 1000, .retryMs = 150, .maxRetryMs = 600, .authRetryMs = 300, .refreshDebounceMs = 20});
        return a;
    }
    QVariantMap params() override { return {{u"host"_s, u"127.0.0.1"_s}, {u"port"_s, m_port}}; }
    void show(int program, int preview) override
    {
        if (preview)
            sim.setPreview(u"Camera %1"_s.arg(preview));
        if (program)
            sim.setProgram(u"Camera %1"_s.arg(program));
    }
    QString key(int cam) override { return u"scene:Camera %1"_s.arg(cam); }
    void breakConnection() override { sim.close(); }
    void restore() override { QVERIFY(sim.listen(m_port)); }

    sim::ObsSim sim;
    quint16 m_port = 0;
};

class TslHarness : public Harness {
public:
    TslHarness(int version, sim::TslSender::Transport transport) : m_version(version), m_transport(transport)
    {
        m_port = transport == sim::TslSender::Transport::Udp ? freeUdpPort() : freeTcpPort();
        sender.setTarget(QHostAddress::LocalHost, m_port, transport, version);
    }
    std::unique_ptr<SourceAdapter> create() override { return std::make_unique<TslAdapter>(); }
    QVariantMap params() override
    {
        return {{u"protocol"_s, m_version == 3 ? u"tsl31"_s : u"tsl50"_s},
                {u"transport"_s, m_transport == sim::TslSender::Transport::Tcp ? u"tcp"_s : u"udp"_s},
                {u"port"_s, m_port},
                // UDP has no connection: silence is the only sign of trouble.
                {u"timeout"_s, m_transport == sim::TslSender::Transport::Udp ? 1 : 0}};
    }
    void prime() override
    {
        if (m_transport == sim::TslSender::Transport::Tcp)
            QVERIFY(sender.connectNow());
        show(m_program, m_preview);
    }
    void show(int program, int preview) override
    {
        m_program = program;
        m_preview = preview;
        for (quint16 cam = 1; cam <= 3; ++cam)
            sender.sendDisplay(cam, name(cam), cam == program, cam == preview);
    }
    QString key(int cam) override { return QString::number(cam); }
    void breakConnection() override
    {
        if (m_transport == sim::TslSender::Transport::Tcp)
            sender.disconnectNow();
        // UDP: just stop sending; the timeout notices.
    }
    void restore() override { prime(); }

    sim::TslSender sender;

private:
    int m_version;
    sim::TslSender::Transport m_transport;
    quint16 m_port = 0;
    int m_program = 1;
    int m_preview = 2;
};

std::unique_ptr<Harness> harnessFor(const QString &type)
{
    if (type == "sim"_L1)
        return std::make_unique<SimHarness>();
    if (type == "vmix"_L1)
        return std::make_unique<VmixHarness>();
    if (type == "obs"_L1)
        return std::make_unique<ObsHarness>();
    if (type == "tsl50-udp"_L1)
        return std::make_unique<TslHarness>(5, sim::TslSender::Transport::Udp);
    if (type == "tsl50-tcp"_L1)
        return std::make_unique<TslHarness>(5, sim::TslSender::Transport::Tcp);
    if (type == "tsl31-udp"_L1)
        return std::make_unique<TslHarness>(3, sim::TslSender::Transport::Udp);
    if (type == "tsl31-tcp"_L1)
        return std::make_unique<TslHarness>(3, sim::TslSender::Transport::Tcp);
    return nullptr;
}

constexpr int kWait = 5000;

} // namespace

class TestAdapters : public QObject {
    Q_OBJECT

private slots:
    void registry()
    {
        QStringList types;
        for (const auto &t : sourceTypes()) {
            types.append(t.type);
            QVERIFY2(t.create, qPrintable(t.type));
            QVERIFY(t.create() != nullptr);
            QVERIFY(!t.name.isEmpty());
        }
        QCOMPARE(types, (QStringList{u"atem"_s, u"vmix"_s, u"obs"_s, u"tsl"_s, u"sim"_s}));
        QVERIFY(createSourceAdapter(u"nope"_s) == nullptr);

        // Defaults filled, numbers clamped, unknown choices reset, extra keys kept.
        const auto p = normalizedParams(u"tsl"_s, {{u"port"_s, 99999}, {u"lamp"_s, u"purple"_s}, {u"x"_s, 1}});
        QCOMPARE(p.value(u"port"_s).toInt(), 65535);
        QCOMPARE(p.value(u"lamp"_s).toString(), u"any"_s);
        QCOMPARE(p.value(u"protocol"_s).toString(), u"tsl50"_s);
        QCOMPARE(p.value(u"x"_s).toInt(), 1);
        QCOMPARE(normalizedParams(u"atem"_s, {{u"meIndex"_s, u"2"_s}}).value(u"meIndex"_s).toInt(), 2);
        QCOMPARE(normalizedParams(u"sim"_s, {{u"inputs"_s, u"junk"_s}}).value(u"inputs"_s).toInt(), 8);

        SourceConfig c;
        c.type = u"vmix"_s;
        c.params = {{u"host"_s, u" 10.0.0.9 "_s}};
        QCOMPARE(sourceSummary(c), u"10.0.0.9"_s);
        c.params.insert(u"port"_s, 9000);
        QCOMPARE(sourceSummary(c), u"10.0.0.9:9000"_s);
        c.type = u"atem"_s;
        c.params = {{u"host"_s, u"10.1.10.12"_s}, {u"meIndex"_s, 1}};
        QCOMPARE(sourceSummary(c), u"10.1.10.12 · M/E 2"_s);
    }

    void conformance_data()
    {
        QTest::addColumn<QString>("type");
        for (const char *t : {"sim", "vmix", "obs", "tsl50-udp", "tsl50-tcp", "tsl31-udp", "tsl31-tcp"})
            QTest::newRow(t) << QString::fromLatin1(t);
    }

    void conformance()
    {
        QFETCH(QString, type);
        auto h = harnessFor(type);
        QVERIFY(h);
        auto adapter = h->create();
        Recorder r(adapter.get());

        // 1. Connect.
        adapter->start(h->params());
        h->prime();
        QTRY_COMPARE_WITH_TIMEOUT(r.status, SourceStatus::Connected, kWait);

        // 2. Inputs, named.
        QTRY_VERIFY_WITH_TIMEOUT(r.input(h->key(1)) && r.input(h->key(2)) && r.input(h->key(3)), kWait);
        QCOMPARE(r.input(h->key(2))->longName, h->name(2));

        const QStringList cams{h->key(1), h->key(2), h->key(3)};

        // 3. Full snapshot, and 4. a change that leaves nothing stale behind.
        h->show(1, 2);
        QTRY_VERIFY_WITH_TIMEOUT(r.exactly(cams, h->key(1), h->key(2)), kWait);
        h->show(2, 3);
        QTRY_VERIFY_WITH_TIMEOUT(r.exactly(cams, h->key(2), h->key(3)), kWait);
        QVERIFY(!r.program(h->key(1)) && !r.preview(h->key(1)));

        // 5. Outage: report Connecting, so stations show Unknown.
        h->breakConnection();
        QTRY_COMPARE_WITH_TIMEOUT(r.status, SourceStatus::Connecting, kWait);

        // 6. Recovery, with the current state.
        h->restore();
        h->show(3, 1);
        QTRY_COMPARE_WITH_TIMEOUT(r.status, SourceStatus::Connected, kWait);
        QTRY_VERIFY_WITH_TIMEOUT(r.exactly(cams, h->key(3), h->key(1)), kWait);

        // 7. Stop: Disabled, then silence.
        adapter->stop();
        QCOMPARE(r.status, SourceStatus::Disabled);
        QTest::qWait(200);
        const int before = r.signals_;
        h->show(1, 2);
        QTest::qWait(700);
        QCOMPARE(r.signals_, before);
    }

    // ---- vMix ----------------------------------------------------------------

    void vmixBindingFollowsReorderedInput()
    {
        VmixHarness h;
        auto adapter = h.create();
        Recorder r(adapter.get());
        adapter->start(h.params());
        QTRY_COMPARE_WITH_TIMEOUT(r.status, SourceStatus::Connected, kWait);
        h.sim.setTally(1, 2);
        const QString cam1 = h.sim.keyOf(1);
        const QStringList cams{cam1, h.sim.keyOf(2), h.sim.keyOf(3)};
        QTRY_VERIFY_WITH_TIMEOUT(r.exactly(cams, cam1, h.sim.keyOf(2)), kWait);

        // Camera 1 moves to position 3; its tally digit moves with it.
        h.sim.moveInput(1, 3);
        QTRY_VERIFY_WITH_TIMEOUT(r.inputs.size() == 3 && r.inputs[2].key == cam1, kWait);
        QVERIFY(r.program(cam1));

        h.sim.renameInput(3, u"Wide shot"_s);
        QTRY_COMPARE_WITH_TIMEOUT(r.input(cam1) ? r.input(cam1)->longName : QString(), u"Wide shot"_s, kWait);

        h.sim.close();
        QTRY_COMPARE_WITH_TIMEOUT(r.status, SourceStatus::Connecting, kWait);
        adapter->stop();
    }

    void vmixNeedsAnAddress()
    {
        VmixAdapter a;
        Recorder r(&a);
        a.start({});
        QCOMPARE(r.status, SourceStatus::Failed);
    }

    // ---- OBS -------------------------------------------------------------------

    void obsNestedScenesGroupsAndTransitions()
    {
        ObsHarness h;
        h.sim.setScenes({u"Show"_s, u"Camera 1"_s, u"Camera 2"_s, u"Camera 3"_s, u"Titles"_s});
        h.sim.setItems(u"Show"_s, {{1, u"Camera 1"_s, true, true, false}, {2, u"Titles"_s, true, false, true}});
        h.sim.setItems(u"Titles"_s, {{1, u"Lower third"_s, true, false, false}, {2, u"Logo"_s, false, false, false}});
        h.sim.setProgram(u"Show"_s);
        auto adapter = h.create();
        Recorder r(adapter.get());
        adapter->start(h.params());
        QTRY_COMPARE_WITH_TIMEOUT(r.status, SourceStatus::Connected, kWait);

        // A group is not a scene of its own.
        QVERIFY(!r.input(u"scene:Titles"_s));
        QVERIFY(r.input(u"source:Lower third"_s));
        QVERIFY(r.program(u"scene:Show"_s));
        QVERIFY(r.program(u"scene:Camera 1"_s)); // nested
        QVERIFY(r.program(u"source:Cam 1"_s));    // through the nested scene
        QVERIFY(r.program(u"source:Lower third"_s)); // through the group
        QVERIFY(!r.program(u"source:Logo"_s));       // hidden in the group
        QVERIFY(r.preview(u"scene:Camera 2"_s));

        h.sim.setItemEnabled(u"Titles"_s, 1, false);
        QTRY_VERIFY_WITH_TIMEOUT(!r.program(u"source:Lower third"_s), kWait);

        // During a transition both scenes are on air.
        h.sim.setProgram(u"Camera 2"_s, true);
        QTRY_VERIFY_WITH_TIMEOUT(r.program(u"scene:Camera 2"_s) && r.program(u"source:Cam 1"_s), kWait);
        QVERIFY(r.tally.inTransition);
        h.sim.endTransition();
        QTRY_VERIFY_WITH_TIMEOUT(!r.program(u"scene:Show"_s) && !r.tally.inTransition, kWait);
        QVERIFY(r.program(u"source:Cam 2"_s));

        h.sim.renameScene(u"Camera 3"_s, u"Close-up"_s);
        QTRY_VERIFY_WITH_TIMEOUT(r.input(u"scene:Close-up"_s) && !r.input(u"scene:Camera 3"_s), kWait);

        h.sim.setStudioMode(false);
        QTRY_VERIFY_WITH_TIMEOUT(!r.preview(u"scene:Camera 2"_s), kWait);
        adapter->stop();
    }

    void obsPassword()
    {
        ObsHarness h;
        h.sim.setPassword(u"supersecret"_s);
        auto adapter = h.create();
        Recorder r(adapter.get());

        QVariantMap p = h.params();
        adapter->start(p);
        QTRY_COMPARE_WITH_TIMEOUT(r.status, SourceStatus::Failed, kWait);
        QVERIFY2(r.detail.contains(u"password"_s), qPrintable(r.detail));

        p.insert(u"password"_s, u"wrong"_s);
        adapter->start(p);
        QTRY_COMPARE_WITH_TIMEOUT(r.status, SourceStatus::Failed, kWait);
        QVERIFY2(r.detail.contains(u"rejected"_s), qPrintable(r.detail));

        p.insert(u"password"_s, u"supersecret"_s);
        adapter->start(p);
        QTRY_COMPARE_WITH_TIMEOUT(r.status, SourceStatus::Connected, kWait);
        adapter->stop();
    }

    // ---- TSL ---------------------------------------------------------------------

    void tslBroadcastScreensAndMapping()
    {
        TslHarness h(5, sim::TslSender::Transport::Udp);
        auto adapter = h.create();
        Recorder r(adapter.get());
        QVariantMap p = h.params();
        p.insert(u"lamp"_s, u"left"_s);
        adapter->start(p);
        QCOMPARE(r.status, SourceStatus::Connecting);
        QVERIFY2(r.detail.contains(u"waiting"_s), qPrintable(r.detail));

        h.sender.sendDisplay(1, u"CAM 1"_s, true, false);
        h.sender.sendDisplay(7, u"Jib"_s, false, true, 2);
        QTRY_VERIFY_WITH_TIMEOUT(r.input(u"1"_s) && r.input(u"2:7"_s), kWait);
        QCOMPARE(r.status, SourceStatus::Connected);
        QCOMPARE(r.input(u"2:7"_s)->longName, u"Jib"_s);
        QVERIFY(r.program(u"1"_s));
        QVERIFY(r.preview(u"2:7"_s));

        // Only the left lamp counts: a red right lamp is ignored.
        tsl::V50Message m;
        m.index = 1;
        m.right = tsl::Red;
        h.sender.sendRaw(tsl::encodeV50(0, {m}));
        QTRY_VERIFY_WITH_TIMEOUT(!r.program(u"1"_s), kWait);
        QCOMPARE(r.input(u"1"_s)->longName, u"CAM 1"_s); // empty text keeps the name

        // Broadcast to every display on every screen: all amber.
        m = {};
        m.index = tsl::kBroadcast;
        m.left = tsl::Amber;
        h.sender.sendRaw(tsl::encodeV50(tsl::kBroadcast, {m}));
        QTRY_VERIFY_WITH_TIMEOUT(r.program(u"1"_s) && r.program(u"2:7"_s) && r.preview(u"1"_s), kWait);
        QCOMPARE(r.inputs.size(), 2); // a broadcast adds no inputs

        // Garbage is ignored.
        h.sender.sendRaw("\x01\x02garbage");
        QTest::qWait(100);
        QCOMPARE(r.status, SourceStatus::Connected);
        adapter->stop();
    }

    void tslPortInUse()
    {
        QUdpSocket squatter;
        QVERIFY(squatter.bind(QHostAddress::Any, 0, QAbstractSocket::DontShareAddress));
        TslAdapter a;
        Recorder r(&a);
        a.start({{u"port"_s, squatter.localPort()}});
        QCOMPARE(r.status, SourceStatus::Failed);
        QVERIFY2(r.detail.contains(u"Cannot listen"_s), qPrintable(r.detail));
    }
};

QTEST_GUILESS_MAIN(TestAdapters)
#include "tst_adapters.moc"
