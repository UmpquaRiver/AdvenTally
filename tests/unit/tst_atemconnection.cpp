// SPDX-License-Identifier: GPL-3.0-or-later
//
// Integration test: the C++ ATEM client against tools/atem-sim (Node), over
// real UDP on localhost. Covers handshake, initial dump, live changes,
// switcher loss (must stop claiming tally) and automatic reconnection.
#include "adapters/atem/atemconnection.h"

#include <QProcess>
#include <QSignalSpy>
#include <QTest>

using adv::atem::AtemConnection;
using Status = adv::atem::AtemConnection::Status;

namespace {
constexpr quint16 kSimPort = 19910; // not 9910, so it never collides with the contract tests
}

class TestAtemConnection : public QObject {
    Q_OBJECT

    QProcess *m_sim = nullptr;
    QByteArray m_simOutput; // member, not a local: readyRead may fire after a failed QTRY returns

    void startSim()
    {
        m_simOutput.clear();
        m_sim = new QProcess(this);
        m_sim->setProcessChannelMode(QProcess::MergedChannels);
        QProcess *sim = m_sim;
        connect(sim, &QProcess::readyRead, this, [this, sim] { m_simOutput += sim->readAll(); });
        m_sim->start(QStringLiteral(ADVENTALLY_NODE),
                     {QStringLiteral(ADVENTALLY_ATEM_SIM), QStringLiteral("--host"), QStringLiteral("127.0.0.1"),
                      QStringLiteral("--port"), QString::number(kSimPort), QStringLiteral("--inputs"), QStringLiteral("4")});
        QVERIFY2(m_sim->waitForStarted(5000), "could not start node");
        // Node can be slow to start on CI runners (Windows especially).
        QTRY_VERIFY_WITH_TIMEOUT(m_simOutput.contains("listening") || m_sim->state() != QProcess::Running, 15000);
        QVERIFY2(m_sim->state() == QProcess::Running, m_simOutput.constData());
    }

    void stopSim()
    {
        if (!m_sim)
            return;
        m_sim->write("q\n");
        if (!m_sim->waitForFinished(3000))
            m_sim->kill();
        m_sim->deleteLater();
        m_sim = nullptr;
    }

    void simCommand(const char *line)
    {
        m_sim->write(line);
        m_sim->write("\n");
    }

private slots:
    void cleanup()
    {
        if (QTest::currentTestFailed() && !m_simOutput.isEmpty())
            qWarning("simulator output:\n%s", m_simOutput.constData());
        stopSim();
    }

    void connectsFollowsChangesAndRecovers()
    {
        startSim();

        AtemConnection atem;
        QSignalSpy statuses(&atem, &AtemConnection::statusChanged);
        atem.connectTo(QStringLiteral("127.0.0.1"), kSimPort);
        QCOMPARE(atem.status(), Status::Connecting);

        // Handshake + initial dump.
        QTRY_COMPARE_WITH_TIMEOUT(atem.status(), Status::Connected, 10000);
        const auto &s = atem.state();
        QCOMPARE(s.productName, QStringLiteral("ATEM Simulator"));
        QCOMPARE(s.mixEffectCount, 1);
        QCOMPARE(s.inputs.size(), 4u);
        QCOMPARE(s.inputs.at(1).longName, QStringLiteral("Camera 1"));
        QCOMPARE(s.mixEffects[0].program, 1); // the CLI starts with PGM 1, PVW 2
        QCOMPARE(s.mixEffects[0].preview, 2);
        QVERIFY(s.tallyBySource.at(1).program);
        QVERIFY(s.tallyBySource.at(2).preview);

        // Live changes.
        simCommand("c");
        QTRY_COMPARE_WITH_TIMEOUT(atem.state().mixEffects[0].program, 2, 2000);
        QCOMPARE(atem.state().mixEffects[0].preview, 1);
        QTRY_VERIFY_WITH_TIMEOUT(atem.state().tallyBySource.at(2).program, 2000);

        simCommand("t"); // start a transition: incoming source is live already
        QTRY_VERIFY_WITH_TIMEOUT(atem.state().mixEffects[0].inTransition, 2000);
        QVERIFY(atem.state().tallyBySource.at(1).program);

        simCommand("r 3 Jib");
        QTRY_COMPARE_WITH_TIMEOUT(atem.state().inputs.at(3).longName, QStringLiteral("Jib"), 2000);

        // Switcher disappears: must leave Connected within the timeout.
        stopSim();
        QTRY_COMPARE_WITH_TIMEOUT(atem.status(), Status::Connecting, AtemConnection::kTimeoutMs + 2000);

        // Switcher comes back: reconnects by itself with fresh state.
        startSim();
        QTRY_COMPARE_WITH_TIMEOUT(atem.status(), Status::Connected, 10000);
        QCOMPARE(atem.state().inputs.at(3).longName, QStringLiteral("Camera 3"));

        atem.disconnectFrom();
        QCOMPARE(atem.status(), Status::Disconnected);
        QVERIFY(statuses.size() >= 4); // Connecting, Connected, Connecting, Connected, Disconnected
    }

    void nothingListeningStaysConnecting()
    {
        AtemConnection atem;
        atem.connectTo(QStringLiteral("127.0.0.1"), kSimPort);
        QTest::qWait(1500);
        QCOMPARE(atem.status(), Status::Connecting);
    }
};

QTEST_GUILESS_MAIN(TestAtemConnection)
#include "tst_atemconnection.moc"
