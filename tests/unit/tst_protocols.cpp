// SPDX-License-Identifier: GPL-3.0-or-later
//
// The byte-level parts of the TSL, vMix and OBS support: encoders and
// decoders round-trip, split input is reassembled, garbage is survived.
#include "adapters/obs/obsmodel.h"
#include "adapters/tsl/tslprotocol.h"
#include "adapters/vmix/vmixprotocol.h"
#include "sources/tsladapter.h"

#include <QTest>

using namespace adv;
using namespace Qt::StringLiterals;

class TestProtocols : public QObject {
    Q_OBJECT

private slots:
    // ---- TSL 3.1 ----------------------------------------------------------------

    void tsl31RoundTrip()
    {
        const QByteArray msg = tsl::encodeV31(5, {true, false, true, false}, u"CAM 5"_s, 2);
        QCOMPARE(msg.size(), tsl::kV31MessageSize);
        QCOMPARE(quint8(msg[0]), quint8(0x85));
        const auto out = tsl::parseV31Datagram(msg);
        QCOMPARE(out.size(), 1);
        QCOMPARE(out[0].version, 3);
        QCOMPARE(out[0].index, quint16(5));
        QCOMPARE(out[0].text.value(), u"CAM 5"_s);
        QCOMPARE(out[0].tally, (std::array<int, 4>{1, 0, 1, 0}));
        QCOMPARE(out[0].brightness, 2);
    }

    void tsl31SeveralPerDatagramAndGarbage()
    {
        const QByteArray a = tsl::encodeV31(1, {true, false, false, false}, u"One"_s);
        const QByteArray b = tsl::encodeV31(2, {false, true, false, false}, u"Two"_s);
        QCOMPARE(tsl::parseV31Datagram(a + b).size(), 2);
        // Junk in front: resynchronise on the next valid message.
        const auto out = tsl::parseV31Datagram("\x01\x7fzz" + a + b);
        QCOMPARE(out.size(), 2);
        QCOMPARE(out[1].text.value(), u"Two"_s);
        // Too short, or an invalid header.
        QVERIFY(tsl::parseV31Datagram(a.left(10)).isEmpty());
        QByteArray bad = a;
        bad[0] = char(0xFF);
        QVERIFY(tsl::parseV31Datagram(bad).isEmpty());
        bad = a;
        bad[1] = char(0x40); // reserved bit set
        QVERIFY(tsl::parseV31Datagram(bad).isEmpty());
    }

    void tsl31StreamByteByByte()
    {
        const QByteArray stream = "noise" + tsl::encodeV31(3, {true, false, false, false}, u"A"_s)
            + tsl::encodeV31(4, {false, true, false, false}, u"B"_s);
        tsl::V31StreamDecoder d;
        QList<tsl::DisplayUpdate> got;
        for (const char c : stream)
            got += d.feed(QByteArrayView(&c, 1));
        QCOMPARE(got.size(), 2);
        QCOMPARE(got[0].index, quint16(3));
        QCOMPARE(got[1].index, quint16(4));
    }

    // ---- TSL 5.0 ----------------------------------------------------------------

    void tsl50RoundTrip_data()
    {
        QTest::addColumn<bool>("utf16");
        QTest::newRow("ascii") << false;
        QTest::newRow("utf16") << true;
    }

    void tsl50RoundTrip()
    {
        QFETCH(bool, utf16);
        tsl::V50Message a{.index = 1, .right = tsl::Red, .textTally = tsl::Off, .left = tsl::Green, .text = u"Kamera 1 ü"_s};
        tsl::V50Message b{.index = 300, .right = tsl::Off, .textTally = tsl::Amber, .left = tsl::Off, .text = u"Two"_s};
        const auto out = tsl::parseV50Packet(tsl::encodeV50(7, {a, b}, utf16));
        QVERIFY(out);
        QCOMPARE(out->size(), 2);
        QCOMPARE((*out)[0].screen, quint16(7));
        QCOMPARE((*out)[0].index, quint16(1));
        QCOMPARE((*out)[0].tally, (std::array<int, 4>{tsl::Red, tsl::Off, tsl::Green, 0}));
        QCOMPARE((*out)[0].text.value(), u"Kamera 1 ü"_s);
        QCOMPARE((*out)[1].index, quint16(300));
        QCOMPARE((*out)[1].tally[1], int(tsl::Amber));
    }

    void tsl50Malformed()
    {
        const QByteArray good = tsl::encodeV50(0, {{.index = 1, .text = u"Cam"_s}});
        QVERIFY(tsl::parseV50Packet(good));
        QVERIFY(!tsl::parseV50Packet(good.left(good.size() - 1))); // PBC says more
        QVERIFY(!tsl::parseV50Packet(QByteArray(4, '\0')));
        QByteArray lying = good;
        lying[10] = char(0x7F); // DMSG length beyond the packet
        QVERIFY(!tsl::parseV50Packet(lying));
        // Screen control packets carry no tally.
        QByteArray control = good;
        control[3] = char(0x02);
        QVERIFY(tsl::parseV50Packet(control));
        QVERIFY(tsl::parseV50Packet(control)->isEmpty());
    }

    void tsl50TcpFramingWithStuffing()
    {
        // Index 0x01FE puts a DLE byte inside the packet.
        const QByteArray p1 = tsl::encodeV50(0, {{.index = 0x01FE, .left = tsl::Red, .text = u"Stuffed"_s}});
        const QByteArray p2 = tsl::encodeV50(0, {{.index = 2, .left = tsl::Green, .text = u"Next"_s}});
        const QByteArray wire = tsl::wrapV50ForTcp(p1) + "\xFE" "\x07" + tsl::wrapV50ForTcp(p2);
        QVERIFY(wire.count(char(0xFE)) > 3);
        tsl::V50StreamDecoder d;
        QList<tsl::DisplayUpdate> got;
        for (const char c : wire)
            got += d.feed(QByteArrayView(&c, 1));
        QCOMPARE(got.size(), 2);
        QCOMPARE(got[0].index, quint16(0x01FE));
        QCOMPARE(got[0].text.value(), u"Stuffed"_s);
        QCOMPARE(got[1].index, quint16(2));
    }

    void tsl50TcpUnwrapped()
    {
        const QByteArray p1 = tsl::encodeV50(0, {{.index = 1, .text = u"A"_s}});
        const QByteArray p2 = tsl::encodeV50(0, {{.index = 2, .text = u"B"_s}});
        tsl::V50StreamDecoder d;
        const QByteArray wire = p1 + p2;
        auto got = d.feed(wire.left(5));
        got += d.feed(wire.mid(5));
        QCOMPARE(got.size(), 2);
        QCOMPARE(got[1].text.value(), u"B"_s);
    }

    void tslMapping()
    {
        tsl::DisplayUpdate v3;
        v3.version = 3;
        v3.tally = {0, 0, 1, 1};
        TslAdapter::Mapping m;
        m.programTally = 3;
        m.previewTally = 4;
        QCOMPARE(TslAdapter::flagsFor(v3, m), (SourceTally::Flags{true, true}));
        m.previewTally = 0;
        QCOMPARE(TslAdapter::flagsFor(v3, m), (SourceTally::Flags{true, false}));

        tsl::DisplayUpdate v5;
        v5.tally = {tsl::Green, tsl::Off, tsl::Red, 0};
        TslAdapter::Mapping any;
        QCOMPARE(TslAdapter::flagsFor(v5, any), (SourceTally::Flags{true, true}));
        any.lamp = u"right"_s;
        QCOMPARE(TslAdapter::flagsFor(v5, any), (SourceTally::Flags{false, true}));
        any.lamp = u"left"_s;
        QCOMPARE(TslAdapter::flagsFor(v5, any), (SourceTally::Flags{true, false}));
    }

    // ---- vMix -------------------------------------------------------------------

    void vmixStream()
    {
        const QByteArray xml = "<vmix>\r\n<inputs/>\r\n</vmix>";
        const QByteArray wire = "SUBSCRIBE OK TALLY\r\nTALLY OK 0120\r\nXML " + QByteArray::number(xml.size()) + "\r\n"
            + xml + "\r\nVERSION OK 27.0\r\n";
        // Every split point gives the same messages.
        for (qsizetype split = 0; split <= wire.size(); ++split) {
            vmix::StreamParser p;
            auto got = p.feed(wire.left(split));
            got += p.feed(wire.mid(split));
            QCOMPARE(got.size(), 4);
            QCOMPARE(got[1].command, u"TALLY"_s);
            QCOMPARE(got[1].detail, QByteArray("0120"));
            QCOMPARE(got[2].command, u"XML"_s);
            QCOMPARE(got[2].detail, xml);
            QCOMPARE(got[3].command, u"VERSION"_s);
        }
        QCOMPARE(vmix::parseTally("0120x"), (QList<int>{0, 1, 2, 0, 0}));
    }

    void vmixLimits()
    {
        vmix::StreamParser p;
        p.feed(QByteArray(vmix::kMaxLine + 10, 'a'));
        QVERIFY(p.failed());
        vmix::StreamParser q;
        q.feed("XML 999999999999\r\n");
        QVERIFY(q.failed());
        vmix::StreamParser r;
        QCOMPARE(r.feed("XML ER no\r\nTALLY OK 1\r\n").size(), 2); // an error reply is not a payload
        QVERIFY(!r.failed());
    }

    void vmixXml()
    {
        const QByteArray xml = R"(<vmix><version>27.0.0.49</version><edition>4K</edition><inputs>
            <input key="aaa" number="1" type="Capture" title="Cam &amp; 1" shortTitle="C1" state="Running">Cam 1
              <overlay index="0" key="zzz"/><list><item>x</item></list></input>
            <input key="bbb" number="2" type="Colour" title="Black" state="Paused">Black</input>
            </inputs><overlays><overlay number="1">2</overlay></overlays>
            <preview>2</preview><active>1</active></vmix>)";
        const auto s = vmix::parseXml(xml);
        QVERIFY(s);
        QCOMPARE(s->version, u"27.0.0.49"_s);
        QCOMPARE(s->edition, u"4K"_s);
        QCOMPARE(s->inputs.size(), 2);
        QCOMPARE(s->inputs[0].title, u"Cam & 1"_s);
        QCOMPARE(s->inputs[0].shortTitle, u"C1"_s);
        QCOMPARE(s->inputs[1].key, u"bbb"_s);
        QCOMPARE(s->active, 1);
        QCOMPARE(s->preview, 2);
        QVERIFY(!vmix::parseXml("<vmix><inputs>"));
    }

    // ---- OBS --------------------------------------------------------------------

    void obsAuth()
    {
        // Computed independently (Python hashlib) from the obs-websocket formula.
        QCOMPARE(obs::authResponse(u"supersecret"_s, u"c2FsdHNhbHQ="_s, u"Y2hhbGxlbmdl"_s),
                 u"Rf30+zyFLsrNxWDQ1G+nQPdL1cCG9TBtL+L+EUz5Qmk="_s);
    }

    void obsModelSurvivesCycles()
    {
        obs::Model m;
        m.scenes = {u"A"_s, u"B"_s};
        m.items[u"A"_s] = {{1, u"B"_s, true, true, false}, {2, u"Mic"_s, true, false, false}};
        m.items[u"B"_s] = {{1, u"A"_s, true, true, false}};
        m.program = u"A"_s;
        const auto t = obs::tallyFor(m);
        QVERIFY(t.byInput.value(u"scene:B"_s).program);
        QVERIFY(t.byInput.value(u"source:Mic"_s).program);
        const auto inputs = obs::inputsFor(m);
        QCOMPARE(inputs.size(), 3);
        QCOMPARE(inputs[0].key, u"scene:A"_s);
        QCOMPARE(inputs[2].key, u"source:Mic"_s);
    }
};

QTEST_GUILESS_MAIN(TestProtocols)
#include "tst_protocols.moc"
