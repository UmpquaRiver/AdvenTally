// SPDX-License-Identifier: GPL-3.0-or-later
#include "talk/talkservice.h"

#include "talk/audiocapture.h"
#include "talk/rtcpeers.h"

#include <opus.h>

#include <QLoggingCategory>

#include <array>
#include <chrono>
#include <cmath>
#include <numbers>

Q_LOGGING_CATEGORY(lcTalk, "adv.talk")

namespace adv {

namespace {
constexpr int kFrameSamples = AudioCapture::kSampleRate * TalkService::kFrameMs / 1000; // 960
constexpr int kMaxPacket = 1500;
} // namespace

TalkService::TalkService(QObject *parent)
    : QObject(parent), m_peers(new RtcPeers(this)), m_capture(std::make_unique<AudioCapture>())
{
    m_micHold.setSingleShot(true);
    m_micHold.setInterval(kMicHoldMs);
    connect(&m_micHold, &QTimer::timeout, this, [this] {
        if (!m_talking)
            closeInput();
    });
    // A tone instead of the microphone, for tests and machines without one.
    if (qEnvironmentVariableIntValue("ADVENTALLY_TALK_TEST_TONE") == 1)
        m_testTone = true;
    m_thread = std::thread([this] { run(); });
}

TalkService::~TalkService()
{
    m_live = false;
    m_stop = true;
    if (m_thread.joinable())
        m_thread.join();
    closeInput();
}

void TalkService::setInputDevice(const QString &name)
{
    if (name == m_device)
        return;
    m_device = name;
    if (m_inputOpen && !m_testTone) {
        closeInput();
        if (m_talking)
            openInput();
    }
}

void TalkService::setGain(float gain)
{
    m_capture->setGain(gain);
}

void TalkService::setTestTone(bool on)
{
    m_testTone = on;
    if (on)
        closeInput();
}

void TalkService::setTalking(bool on, const QList<int> &stations)
{
    const bool changed = on != m_talking;
    m_talking = on;
    if (on) {
        m_targets = stations;
        m_micHold.stop();
        if (!m_testTone && !m_inputOpen)
            openInput();
        updateRecipients();
        m_live = true;
    } else {
        m_live = false;
        m_micHold.start();
    }
    if (changed) {
        qCInfo(lcTalk) << (on ? "talk to" : "talk off") << (on ? m_targets : QList<int>{});
        emit talkingChanged(on);
    }
}

bool TalkService::reaches(std::optional<int> station) const
{
    if (m_targets.isEmpty())
        return true;
    return station && m_targets.contains(*station);
}

void TalkService::setListeners(const QList<Listener> &listeners)
{
    m_listeners = listeners;
    updateRecipients();
}

void TalkService::updateRecipients()
{
    std::vector<int> ids;
    for (const auto &l : std::as_const(m_listeners)) {
        if (reaches(l.station))
            ids.push_back(l.connectionId);
    }
    std::lock_guard lock(m_mutex);
    m_recipients = std::move(ids);
}

float TalkService::takeLevel()
{
    if (m_testTone)
        return m_live ? m_toneLevel.load() : 0.0F;
    return m_inputOpen ? m_capture->takePeak() : 0.0F;
}

void TalkService::openInput()
{
    QString error;
    if (!m_capture->start(m_device, &error)) {
        qCWarning(lcTalk) << "microphone:" << error;
        emit failed(error);
        return;
    }
    m_inputOpen = true;
}

void TalkService::closeInput()
{
    if (!m_inputOpen)
        return;
    m_inputOpen = false;
    m_capture->stop();
}

void TalkService::run()
{
    int err = 0;
    OpusEncoder *encoder = opus_encoder_create(AudioCapture::kSampleRate, 1, OPUS_APPLICATION_VOIP, &err);
    if (err != OPUS_OK || encoder == nullptr) {
        qCCritical(lcTalk) << "Opus encoder:" << opus_strerror(err);
        return;
    }
    opus_encoder_ctl(encoder, OPUS_SET_BITRATE(kBitrate));
    opus_encoder_ctl(encoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    opus_encoder_ctl(encoder, OPUS_SET_INBAND_FEC(1));
    opus_encoder_ctl(encoder, OPUS_SET_PACKET_LOSS_PERC(10));

    using Clock = std::chrono::steady_clock;
    const auto epoch = Clock::now();
    std::array<float, kFrameSamples> pcm{};
    std::array<unsigned char, kMaxPacket> packet{};
    std::vector<int> recipients;
    bool wasLive = false;
    double mediaStart = 0.0;
    std::int64_t frameIndex = 0;
    double tonePhase = 0.0;
    auto nextToneFrame = Clock::now();

    while (!m_stop) {
        const bool live = m_live;
        if (live && !wasLive) {
            opus_encoder_ctl(encoder, OPUS_RESET_STATE);
            mediaStart = std::chrono::duration<double>(Clock::now() - epoch).count();
            frameIndex = 0;
            nextToneFrame = Clock::now();
            if (m_inputOpen)
                m_capture->discard(); // only what is said after pressing Talk
        }
        wasLive = live;

        if (!live) {
            if (m_inputOpen)
                m_capture->discard();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }

        if (m_testTone) {
            std::this_thread::sleep_until(nextToneFrame);
            nextToneFrame += std::chrono::milliseconds(kFrameMs);
            constexpr double step = 2.0 * std::numbers::pi * 440.0 / AudioCapture::kSampleRate;
            for (float &s : pcm) {
                s = static_cast<float>(0.3 * std::sin(tonePhase));
                tonePhase += step;
            }
            tonePhase = std::fmod(tonePhase, 2.0 * std::numbers::pi);
            m_toneLevel = 0.3F;
        } else {
            if (!m_inputOpen || m_capture->available() < pcm.size()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
                continue;
            }
            m_capture->read(pcm.data(), pcm.size());
        }

        const int bytes = opus_encode_float(encoder, pcm.data(), kFrameSamples, packet.data(), kMaxPacket);
        if (bytes < 0) {
            qCWarning(lcTalk) << "Opus encode:" << opus_strerror(bytes);
            continue;
        }
        {
            std::lock_guard lock(m_mutex);
            recipients = m_recipients;
        }
        const QByteArray frame(reinterpret_cast<const char *>(packet.data()), bytes);
        m_peers->sendFrame(recipients, frame, mediaStart + static_cast<double>(frameIndex) * kFrameMs / 1000.0);
        ++frameIndex;
    }
    opus_encoder_destroy(encoder);
}

} // namespace adv
