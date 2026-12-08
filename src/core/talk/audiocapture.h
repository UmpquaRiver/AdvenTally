// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>

#include <cstddef>
#include <memory>

namespace adv {

/**
 * The admin's microphone: 48 kHz mono float samples from the system's
 * capture API (WASAPI, CoreAudio, PulseAudio/PipeWire or ALSA, through
 * miniaudio).
 *
 * The capture callback runs on the audio thread: it applies the gain and a
 * high-pass filter, tracks the peak level and writes into a lock-free ring.
 * One other thread reads the ring with read().
 */
class AudioCapture {
public:
    static constexpr int kSampleRate = 48000;

    struct Device {
        QString name;
        bool isDefault = false;
    };

    AudioCapture();
    ~AudioCapture();
    AudioCapture(const AudioCapture &) = delete;
    AudioCapture &operator=(const AudioCapture &) = delete;

    /** Microphones the system offers now. */
    [[nodiscard]] static QList<Device> inputDevices();

    /**
     * Open and start a microphone by name (empty or not found: the
     * system default).
     * @return false (and sets *error) when no microphone can be opened.
     */
    bool start(const QString &deviceName, QString *error = nullptr);
    void stop();
    [[nodiscard]] bool running() const;

    /** Linear gain applied before encoding (1.0 = unchanged). Any thread. */
    void setGain(float gain);

    /** Highest absolute sample since the last call, 0..1. Any thread. */
    float takePeak();

    /** Reader thread: copy up to `count` samples; returns how many. */
    std::size_t read(float *out, std::size_t count);
    [[nodiscard]] std::size_t available() const;
    /** Reader thread: drop everything buffered. */
    void discard();

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace adv
