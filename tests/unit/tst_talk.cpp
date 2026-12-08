// SPDX-License-Identifier: GPL-3.0-or-later
//
// Push-to-talk end to end: a real core (test tone instead of a microphone)
// and "phones" that signal over the remotes' WebSocket and receive the
// audio with libdatachannel, as a browser would. Checks who hears what and
// that the audio decodes to the tone.
#include "core.h"
#include "talk/rtcpeers.h"
#include "talk/talkservice.h"

#include <opus.h>
#include <rtc/rtc.hpp>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QTemporaryDir>
#include <QTest>
#include <QUdpSocket>
#include <QWebSocket>

#include <atomic>
#include <cmath>
#include <mutex>

using namespace adv;
using namespace Qt::StringLiterals;

namespace {

/** A web remote with audio on: WebSocket signaling, WebRTC receive. */
class Phone {
public:
    QWebSocket ws;
    QList<QJsonObject> messages;
    std::shared_ptr<rtc::PeerConnection> pc;
    std::atomic<bool> connected{false};
    std::atomic<int> packets{0};

    Phone(quint16 port, std::optional<int> station)
    {
        ws.setProxy(QNetworkProxy::NoProxy);
        QObject::connect(&ws, &QWebSocket::connected, &ws, [this, station] {
            send({{"type"_L1, u"hello"_s},
                  {"clientId"_L1, u"phone-%1"_s.arg(station.value_or(0))},
                  {"caps"_L1, QJsonArray{u"heartbeat"_s, u"presence"_s, u"audio"_s}},
                  {"stationNumber"_L1, station ? QJsonValue(*station) : QJsonValue()}});
            send({{"type"_L1, u"rtc.start"_s}});
        });
        QObject::connect(&ws, &QWebSocket::textMessageReceived, &ws, [this](const QString &t) {
            const QJsonObject msg = QJsonDocument::fromJson(t.toUtf8()).object();
            messages.append(msg);
            if (msg.value("type"_L1).toString() == "rtc.offer"_L1)
                answer(msg.value("sdp"_L1).toString());
        });
        ws.open(QUrl(u"ws://127.0.0.1:%1/"_s.arg(port)));
    }
    ~Phone()
    {
        if (pc) {
            pc->resetCallbacks();
            pc->close();
        }
        if (m_track)
            m_track->resetCallbacks();
        std::lock_guard lock(m_mutex);
        if (m_decoder != nullptr)
            opus_decoder_destroy(m_decoder);
    }

    void send(QJsonObject msg)
    {
        msg.insert("v"_L1, 2);
        ws.sendTextMessage(QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact)));
    }

    /** The last talk.state this phone got: {active, toMe}. */
    std::pair<bool, bool> talkState() const
    {
        for (auto it = messages.crbegin(); it != messages.crend(); ++it) {
            if (it->value("type"_L1).toString() == "talk.state"_L1)
                return {it->value("active"_L1).toBool(), it->value("toMe"_L1).toBool()};
        }
        return {false, false};
    }

    /** RMS of the decoded audio received so far. */
    double rms()
    {
        std::lock_guard lock(m_mutex);
        return m_samples == 0 ? 0.0 : std::sqrt(m_sumSquares / static_cast<double>(m_samples));
    }

private:
    void answer(const QString &sdp)
    {
        pc = std::make_shared<rtc::PeerConnection>();
        pc->onStateChange([this](rtc::PeerConnection::State s) {
            connected = s == rtc::PeerConnection::State::Connected;
        });
        pc->onTrack([this](std::shared_ptr<rtc::Track> track) {
            m_track = track;
            track->onMessage([this](rtc::message_variant m) {
                if (const auto *bin = std::get_if<rtc::binary>(&m))
                    onRtp(*bin);
            });
        });
        pc->onGatheringStateChange([this](rtc::PeerConnection::GatheringState s) {
            if (s != rtc::PeerConnection::GatheringState::Complete)
                return;
            const QString local = QString::fromStdString(std::string(*pc->localDescription()));
            QMetaObject::invokeMethod(&ws, [this, local] {
                send({{"type"_L1, u"rtc.answer"_s}, {"sdp"_L1, local}});
            }, Qt::QueuedConnection);
        });
        pc->setRemoteDescription(rtc::Description(sdp.toStdString(), rtc::Description::Type::Offer));
    }

    void onRtp(const rtc::binary &packet)
    {
        if (packet.size() < 12)
            return;
        const auto b0 = std::to_integer<int>(packet[0]);
        const auto pt = std::to_integer<int>(packet[1]) & 0x7f;
        if ((b0 >> 6) != 2 || pt != 111) // RTCP and anything else
            return;
        std::size_t offset = 12 + 4 * static_cast<std::size_t>(b0 & 0x0f);
        if ((b0 & 0x10) != 0 && packet.size() >= offset + 4) { // header extension
            const auto words = (std::to_integer<std::size_t>(packet[offset + 2]) << 8)
                | std::to_integer<std::size_t>(packet[offset + 3]);
            offset += 4 + 4 * words;
        }
        if (offset >= packet.size())
            return;
        ++packets;

        std::lock_guard lock(m_mutex);
        if (m_decoder == nullptr) {
            int err = 0;
            m_decoder = opus_decoder_create(48000, 1, &err);
        }
        float pcm[5760];
        const int n = opus_decode_float(m_decoder,
                                        reinterpret_cast<const unsigned char *>(packet.data() + offset),
                                        static_cast<opus_int32>(packet.size() - offset), pcm, 5760, 0);
        for (int i = 0; i < n; ++i) {
            m_sumSquares += static_cast<double>(pcm[i]) * pcm[i];
            ++m_samples;
        }
    }

    std::shared_ptr<rtc::Track> m_track;
    std::mutex m_mutex;
    OpusDecoder *m_decoder = nullptr;
    double m_sumSquares = 0.0;
    std::int64_t m_samples = 0;
};

Station station(int number)
{
    Station s;
    s.number = number;
    s.name = u"Camera %1"_s.arg(number);
    return s;
}

} // namespace

class TestTalk : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;
    std::unique_ptr<Core> m_core;

private slots:
    void init()
    {
        Core::Options o;
        o.configPath = m_dir.filePath(u"config.json"_s);
        o.listenAddress = QHostAddress::LocalHost;
        o.port = 0;
        m_core = std::make_unique<Core>(o);
        QString error;
        QVERIFY2(m_core->start(&error), qPrintable(error));
        m_core->setStations({station(3), station(5)});
        m_core->talk().setTestTone(true);
    }
    void cleanup() { m_core.reset(); }

    void talkReachesOnlyTheChosenStations()
    {
        const quint16 port = m_core->webPort();
        Phone cam3(port, 3);
        Phone cam5(port, 5);
        Phone all(port, std::nullopt);
        QTRY_VERIFY_WITH_TIMEOUT(cam3.connected && cam5.connected && all.connected, 15000);
        QCOMPARE(m_core->talk().peers().count(), 3);

        // To station 3 only.
        m_core->setTalking(true, {3});
        QTRY_VERIFY_WITH_TIMEOUT(cam3.packets > 25, 5000);
        QCOMPARE(cam5.packets.load(), 0);
        QCOMPARE(all.packets.load(), 0);
        QTRY_COMPARE(cam3.talkState(), std::make_pair(true, true));
        QTRY_COMPARE(cam5.talkState(), std::make_pair(true, false));
        QTRY_COMPARE(all.talkState(), std::make_pair(true, false));
        // The 440 Hz test tone at 0.3 has an RMS of about 0.21.
        QVERIFY2(cam3.rms() > 0.1, qPrintable(QString::number(cam3.rms())));

        m_core->setTalking(false, {});
        QTRY_COMPARE(cam3.talkState(), std::make_pair(false, false));
        QTest::qWait(200);
        const int afterStop = cam3.packets;
        QTest::qWait(300);
        QCOMPARE(cam3.packets.load(), afterStop);

        // To everyone, including the all-cameras view.
        m_core->setTalking(true, {});
        QTRY_VERIFY_WITH_TIMEOUT(cam5.packets > 10 && all.packets > 10, 5000);
        QTRY_COMPARE(all.talkState(), std::make_pair(true, true));
        m_core->setTalking(false, {});
    }

    void talkWorksWhenTheUdpPortIsTaken()
    {
        // Another program (or a Windows port reservation) holds the UDP port.
        QUdpSocket squatter;
        QVERIFY(squatter.bind(QHostAddress::Any, m_core->webPort(), QUdpSocket::DontShareAddress));
        Phone cam3(m_core->webPort(), 3);
        QTRY_VERIFY_WITH_TIMEOUT(cam3.connected, 15000);
        m_core->setTalking(true, {3});
        QTRY_VERIFY_WITH_TIMEOUT(cam3.packets > 10, 5000);
        m_core->setTalking(false, {});
    }

    void aClosedRemoteLosesItsAudioConnection()
    {
        auto phone = std::make_unique<Phone>(m_core->webPort(), 3);
        QTRY_VERIFY_WITH_TIMEOUT(phone->connected, 15000);
        QCOMPARE(m_core->talk().peers().count(), 1);
        phone.reset();
        QTRY_COMPARE_WITH_TIMEOUT(m_core->talk().peers().count(), 0, 20000);
    }
};

QTEST_GUILESS_MAIN(TestTalk)
#include "tst_talk.moc"
