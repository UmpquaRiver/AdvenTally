// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace adv {

class AudioCapture;
class RtcPeers;

/**
 * Push-to-talk from the admin to the web remotes (one way).
 *
 * While talking, an encoder thread reads 20 ms of microphone audio at a
 * time, encodes it once with Opus and sends the same frame to every remote
 * that should hear it. Who hears it follows the chat's targeting: everyone,
 * or the remotes showing one of the chosen stations. A remote on the
 * all-cameras view hears only talk to everyone.
 *
 * The microphone opens when talking starts and closes a few seconds after
 * it stops (so a quick follow-up starts instantly). With setTestTone() a
 * 440 Hz tone replaces the microphone (tests, and machines without one).
 */
class TalkService : public QObject {
    Q_OBJECT

public:
    static constexpr int kFrameMs = 20;
    static constexpr int kBitrate = 32000;
    static constexpr int kMicHoldMs = 5000;

    /** A remote that may hear talk. */
    struct Listener {
        int connectionId = 0;
        std::optional<int> station; ///< nullopt: the all-cameras view
    };

    explicit TalkService(QObject *parent = nullptr);
    ~TalkService() override;

    [[nodiscard]] RtcPeers &peers() { return *m_peers; }

    void setInputDevice(const QString &name);
    void setGain(float gain);
    void setTestTone(bool on);

    /** Start or stop talking. `stations` empty: everyone. */
    void setTalking(bool on, const QList<int> &stations = {});
    [[nodiscard]] bool talking() const { return m_talking; }
    [[nodiscard]] QList<int> targets() const { return m_targets; }
    /** Would a remote on `station` hear the current (or next) talk? */
    [[nodiscard]] bool reaches(std::optional<int> station) const;

    /** The remotes connected now (their audio connection may not be up). */
    void setListeners(const QList<Listener> &listeners);

    /** Microphone peak since the last call, 0..1. */
    float takeLevel();

signals:
    void talkingChanged(bool talking);
    /** The microphone failed to open (shown to the admin). */
    void failed(const QString &message);

private:
    void updateRecipients();
    void run();
    void openInput();
    void closeInput();

    RtcPeers *m_peers;
    std::unique_ptr<AudioCapture> m_capture;
    QString m_device;
    bool m_talking = false;
    QList<int> m_targets;
    QList<Listener> m_listeners;
    QTimer m_micHold;

    // Shared with the encoder thread.
    std::mutex m_mutex;
    std::vector<int> m_recipients;
    std::atomic<bool> m_live{false};      ///< encode and send
    std::atomic<bool> m_inputOpen{false};
    std::atomic<bool> m_testTone{false};
    std::atomic<bool> m_stop{false};
    std::atomic<float> m_toneLevel{0.0F};
    std::thread m_thread;
};

} // namespace adv
