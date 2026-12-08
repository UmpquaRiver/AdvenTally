// SPDX-License-Identifier: GPL-3.0-or-later
#include "talk/audiocapture.h"

#include "talk/spscring.h"

#include <miniaudio.h>

#include <QLoggingCategory>

#include <algorithm>
#include <atomic>
#include <cmath>

Q_LOGGING_CATEGORY(lcCapture, "adv.talk.capture")

namespace adv {

namespace {

// About 680 ms at 48 kHz: plenty for an encoder thread that reads every few ms.
using Ring = SpscRing<32768>;

QString nameOf(const ma_device_info &info)
{
    return QString::fromUtf8(info.name);
}

} // namespace

struct AudioCapture::Impl {
    ma_context context{};
    bool contextReady = false;
    ma_device device{};
    bool deviceReady = false;

    Ring ring;
    std::atomic<float> gain{1.0F};
    std::atomic<float> peak{0.0F};

    // Audio thread only: one-pole high-pass (~100 Hz) against rumble and handling noise.
    float hpPrevIn = 0.0F;
    float hpPrevOut = 0.0F;

    static void onData(ma_device *device, void *, const void *input, ma_uint32 frames)
    {
        auto *self = static_cast<Impl *>(device->pUserData);
        if (input == nullptr)
            return;
        const auto *in = static_cast<const float *>(input);
        constexpr float a = 0.987F; // RC / (RC + dt) for 100 Hz at 48 kHz
        const float g = self->gain.load(std::memory_order_relaxed);

        float block[256];
        float peak = 0.0F;
        ma_uint32 done = 0;
        while (done < frames) {
            const ma_uint32 n = std::min<ma_uint32>(frames - done, 256);
            for (ma_uint32 i = 0; i < n; ++i) {
                const float x = in[done + i];
                const float y = a * (self->hpPrevOut + x - self->hpPrevIn);
                self->hpPrevIn = x;
                self->hpPrevOut = y;
                const float s = std::clamp(y * g, -1.0F, 1.0F);
                peak = std::max(peak, std::fabs(s));
                block[i] = s;
            }
            self->ring.write(block, n);
            done += n;
        }
        float prev = self->peak.load(std::memory_order_relaxed);
        while (peak > prev && !self->peak.compare_exchange_weak(prev, peak, std::memory_order_relaxed)) {
        }
    }

    bool ensureContext(QString *error)
    {
        if (contextReady)
            return true;
        if (ma_context_init(nullptr, 0, nullptr, &context) != MA_SUCCESS) {
            if (error)
                *error = QStringLiteral("No audio system is available.");
            return false;
        }
        contextReady = true;
        return true;
    }
};

AudioCapture::AudioCapture() : d(std::make_unique<Impl>()) {}

AudioCapture::~AudioCapture()
{
    stop();
    if (d->contextReady)
        ma_context_uninit(&d->context);
}

QList<AudioCapture::Device> AudioCapture::inputDevices()
{
    QList<Device> out;
    ma_context context;
    if (ma_context_init(nullptr, 0, nullptr, &context) != MA_SUCCESS)
        return out;
    ma_device_info *capture = nullptr;
    ma_uint32 count = 0;
    if (ma_context_get_devices(&context, nullptr, nullptr, &capture, &count) == MA_SUCCESS) {
        for (ma_uint32 i = 0; i < count; ++i)
            out.append({nameOf(capture[i]), capture[i].isDefault != 0});
    }
    ma_context_uninit(&context);
    return out;
}

bool AudioCapture::start(const QString &deviceName, QString *error)
{
    stop();
    if (!d->ensureContext(error))
        return false;

    ma_device_config config = ma_device_config_init(ma_device_type_capture);
    config.capture.format = ma_format_f32;
    config.capture.channels = 1;
    config.sampleRate = kSampleRate;
    config.periodSizeInMilliseconds = 10;
    config.dataCallback = &Impl::onData;
    config.pUserData = d.get();

    ma_device_info *capture = nullptr;
    ma_uint32 count = 0;
    ma_device_id chosen{};
    if (!deviceName.isEmpty()
        && ma_context_get_devices(&d->context, nullptr, nullptr, &capture, &count) == MA_SUCCESS) {
        for (ma_uint32 i = 0; i < count; ++i) {
            if (nameOf(capture[i]) == deviceName) {
                chosen = capture[i].id;
                config.capture.pDeviceID = &chosen;
                break;
            }
        }
        if (config.capture.pDeviceID == nullptr)
            qCWarning(lcCapture) << "microphone" << deviceName << "not found; using the default";
    }

    d->hpPrevIn = d->hpPrevOut = 0.0F;
    if (ma_device_init(&d->context, &config, &d->device) != MA_SUCCESS) {
        if (error)
            *error = QStringLiteral("The microphone could not be opened.");
        return false;
    }
    d->deviceReady = true;
    if (ma_device_start(&d->device) != MA_SUCCESS) {
        stop();
        if (error)
            *error = QStringLiteral("The microphone could not be started.");
        return false;
    }
    qCInfo(lcCapture) << "microphone open:" << QString::fromUtf8(d->device.capture.name);
    return true;
}

void AudioCapture::stop()
{
    if (!d->deviceReady)
        return;
    ma_device_uninit(&d->device); // stops and waits for the callback
    d->deviceReady = false;
    d->peak.store(0.0F);
}

bool AudioCapture::running() const
{
    return d->deviceReady && ma_device_is_started(&d->device);
}

void AudioCapture::setGain(float gain)
{
    d->gain.store(std::clamp(gain, 0.0F, 8.0F));
}

float AudioCapture::takePeak()
{
    return d->peak.exchange(0.0F);
}

std::size_t AudioCapture::read(float *out, std::size_t count)
{
    return d->ring.read(out, count);
}

std::size_t AudioCapture::available() const
{
    return d->ring.available();
}

void AudioCapture::discard()
{
    d->ring.clear();
}

} // namespace adv
