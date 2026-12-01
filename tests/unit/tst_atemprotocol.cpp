// SPDX-License-Identifier: GPL-3.0-or-later
#include "adapters/atem/atemprotocol.h"

#include <QTest>
#include <QtEndian>

using namespace adv::atem;

namespace {

QByteArray be16(std::uint16_t v)
{
    QByteArray b(2, '\0');
    qToBigEndian<quint16>(v, b.data());
    return b;
}

QByteArray command(const char *name, const QByteArray &body)
{
    return be16(static_cast<std::uint16_t>(8 + body.size())) + QByteArray(2, '\0') + QByteArray(name, 4) + body;
}

QByteArray packet(std::uint8_t flags, std::uint16_t session, std::uint16_t packetId, const QByteArray &payload = {})
{
    QByteArray p(kHeaderSize, '\0');
    qToBigEndian<quint16>(static_cast<std::uint16_t>((flags << 11) | (kHeaderSize + payload.size())), p.data());
    qToBigEndian<quint16>(session, p.data() + 2);
    qToBigEndian<quint16>(packetId, p.data() + 10);
    return p + payload;
}

QByteArray padded(const QByteArray &s, qsizetype size)
{
    QByteArray out = s.left(size);
    out.resize(size, '\0');
    return out;
}

QByteArray inPr(std::uint16_t id, const QByteArray &longName, const QByteArray &shortName)
{
    QByteArray b = be16(id) + padded(longName, 20) + padded(shortName, 4);
    b.resize(36, '\0');
    return command("InPr", b);
}

QByteArray meSource(const char *name, std::uint8_t me, std::uint16_t source)
{
    return command(name, QByteArray(1, static_cast<char>(me)) + QByteArray(1, '\0') + be16(source));
}

SwitcherState withOneMe()
{
    SwitcherState s;
    applyCommand(s, splitCommands(command("_top", QByteArray(24, '\x01').left(1) + QByteArray(23, '\0'))).front());
    return s;
}

} // namespace

class TestAtemProtocol : public QObject {
    Q_OBJECT

private slots:
    void helloMatchesOfficialClients()
    {
        const QByteArray hello = buildHello();
        QCOMPARE(hello.size(), 20);
        const auto h = parseHeader(hello);
        QVERIFY(h);
        QCOMPARE(h->flags, Flag::NewSessionId);
        QCOMPARE(h->length, 20);
        QCOMPARE(h->sessionId, 0x53AB);
    }

    void ackRoundTrips()
    {
        const auto h = parseHeader(buildAck(0x8001, 1234));
        QVERIFY(h);
        QCOMPARE(h->flags, Flag::AckReply);
        QCOMPARE(h->sessionId, 0x8001);
        QCOMPARE(h->ackedPacketId, 1234);
    }

    void headerRejectsBadLengths()
    {
        QVERIFY(!parseHeader(QByteArray(11, '\0')));
        QByteArray p = packet(Flag::AckRequest, 1, 1, "abcd");
        QVERIFY(parseHeader(p));
        p.append('x'); // datagram longer than its declared length
        QVERIFY(!parseHeader(p));
    }

    void splitsCommandsAndStopsAtMalformedData()
    {
        const QByteArray two = command("PrgI", QByteArray(4, '\0')) + command("InCm", QByteArray(4, '\0'));
        auto cmds = splitCommands(two);
        QCOMPARE(cmds.size(), 2u);
        QCOMPARE(cmds[0].name, QByteArray("PrgI"));
        QCOMPARE(cmds[1].name, QByteArray("InCm"));
        QCOMPARE(cmds[0].body.size(), 4);

        QByteArray overrun = command("PrgI", QByteArray(4, '\0'));
        qToBigEndian<quint16>(200, overrun.data()); // claims more bytes than exist
        QVERIFY(splitCommands(overrun).empty());

        QByteArray tooShort = command("PrgI", QByteArray(4, '\0'));
        qToBigEndian<quint16>(4, tooShort.data()); // shorter than its own header
        QVERIFY(splitCommands(tooShort).empty());

        QVERIFY(splitCommands(QByteArrayView("\x00\x08", 2)).empty());
    }

    void decodesDeviceInfo()
    {
        SwitcherState s;
        QByteArray ver(4, '\0');
        qToBigEndian<quint32>(0x0002001E, ver.data());
        QCOMPARE(applyCommand(s, splitCommands(command("_ver", ver)).front()), unsigned(InfoChanged));
        QCOMPARE(s.protocolVersion, 0x0002001Eu);

        QCOMPARE(applyCommand(s, splitCommands(command("_pin", padded("ATEM Mini Pro", 44))).front()), unsigned(InfoChanged));
        QCOMPARE(s.productName, QStringLiteral("ATEM Mini Pro"));
    }

    void decodesInputNamesIncludingUtf8AndFullWidth()
    {
        SwitcherState s;
        applyCommand(s, splitCommands(inPr(2, "Caméra Jib", "JIB")).front());
        applyCommand(s, splitCommands(inPr(3, "ABCDEFGHIJKLMNOPQRST", "WXYZ")).front()); // no terminator
        QCOMPARE(s.inputs.at(2).longName, QStringLiteral("Caméra Jib"));
        QCOMPARE(s.inputs.at(2).shortName, QStringLiteral("JIB"));
        QCOMPARE(s.inputs.at(3).longName, QStringLiteral("ABCDEFGHIJKLMNOPQRST"));
        QCOMPARE(s.inputs.at(3).shortName, QStringLiteral("WXYZ"));
    }

    void programPreviewAndTransition()
    {
        SwitcherState s = withOneMe();
        QCOMPARE(s.mixEffectCount, 1);
        applyCommand(s, splitCommands(meSource("PrgI", 0, 2)).front());
        applyCommand(s, splitCommands(meSource("PrvI", 0, 3)).front());
        QCOMPARE(s.mixEffects[0].program, 2);
        QCOMPARE(s.mixEffects[0].preview, 3);

        applyCommand(s, splitCommands(command("TrPs", QByteArray("\x00\x01\x0f\x00\x13\x88\x00\x00", 8))).front());
        QVERIFY(s.mixEffects[0].inTransition);
    }

    void ignoresUnannouncedMixEffects()
    {
        SwitcherState s = withOneMe();
        QCOMPARE(applyCommand(s, splitCommands(meSource("PrgI", 3, 2)).front()), unsigned(NoChange));
        QCOMPARE(s.mixEffects.size(), 1u);
    }

    void decodesSwitcherComputedTally()
    {
        // 3 sources: 1 = program, 2 = preview, 3 = both (mid-transition)
        const QByteArray body = be16(3) + be16(1) + "\x01" + be16(2) + "\x02" + be16(3) + "\x03";
        SwitcherState s;
        QCOMPARE(applyCommand(s, splitCommands(command("TlSr", body)).front()), unsigned(TallyChanged));
        QVERIFY(s.tallyBySource.at(1).program && !s.tallyBySource.at(1).preview);
        QVERIFY(!s.tallyBySource.at(2).program && s.tallyBySource.at(2).preview);
        QVERIFY(s.tallyBySource.at(3).program && s.tallyBySource.at(3).preview);
    }

    void truncatedTallyIsIgnored()
    {
        const QByteArray body = be16(5) + be16(1) + "\x01"; // claims 5 entries, has 1
        SwitcherState s;
        QCOMPARE(applyCommand(s, splitCommands(command("TlSr", body)).front()), unsigned(NoChange));
        QVERIFY(s.tallyBySource.empty());
    }

    void shortBodiesAndUnknownCommandsAreIgnored()
    {
        SwitcherState s = withOneMe();
        for (const char *name : {"_ver", "_pin", "InPr", "PrgI", "PrvI", "TrPs", "TlSr"})
            QCOMPARE(applyCommand(s, splitCommands(command(name, QByteArray(1, '\0'))).front()), unsigned(NoChange));
        QCOMPARE(applyCommand(s, splitCommands(command("Zzzz", QByteArray(8, '\0'))).front()), unsigned(NoChange));
    }

    void initComplete()
    {
        SwitcherState s;
        QCOMPARE(applyCommand(s, splitCommands(command("InCm", QByteArray(4, '\0'))).front()), unsigned(InitCompleted));
        QVERIFY(s.initComplete);
    }
};

QTEST_APPLESS_MAIN(TestAtemProtocol)
#include "tst_atemprotocol.moc"
