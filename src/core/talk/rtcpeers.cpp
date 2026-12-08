// SPDX-License-Identifier: GPL-3.0-or-later
#include "talk/rtcpeers.h"

#include <rtc/rtc.hpp>

#include <QLoggingCategory>
#include <QRandomGenerator>

#if defined(_WIN32)
#include <mbedtls/threading.h>
#endif

#include <atomic>

Q_LOGGING_CATEGORY(lcRtc, "adv.talk.rtc")

namespace adv {

namespace {

constexpr int kOpusPayloadType = 111;
// Mono speech; in-band FEC lets the browser rebuild a lost packet from the next one.
constexpr const char *kOpusProfile = "minptime=10;useinbandfec=1";

#if defined(_WIN32)
// MBEDTLS_THREADING_ALT (cmake/mbedtls): std::mutex behind Mbed TLS's mutex type.
void mutexInit(mbedtls_threading_mutex_t *m) { m->handle = new std::mutex; }
void mutexFree(mbedtls_threading_mutex_t *m)
{
    delete static_cast<std::mutex *>(m->handle);
    m->handle = nullptr;
}
int mutexLock(mbedtls_threading_mutex_t *m)
{
    if (m == nullptr || m->handle == nullptr)
        return MBEDTLS_ERR_THREADING_BAD_INPUT_DATA;
    static_cast<std::mutex *>(m->handle)->lock();
    return 0;
}
int mutexUnlock(mbedtls_threading_mutex_t *m)
{
    if (m == nullptr || m->handle == nullptr)
        return MBEDTLS_ERR_THREADING_BAD_INPUT_DATA;
    static_cast<std::mutex *>(m->handle)->unlock();
    return 0;
}
#endif

void initOnce()
{
    static std::once_flag once;
    std::call_once(once, [] {
#if defined(_WIN32)
        mbedtls_threading_set_alt(mutexInit, mutexFree, mutexLock, mutexUnlock);
#endif
        rtc::InitLogger(rtc::LogLevel::Warning, [](rtc::LogLevel level, const std::string &message) {
            if (level <= rtc::LogLevel::Error)
                qCWarning(lcRtc).noquote() << QString::fromStdString(message);
            else
                qCInfo(lcRtc).noquote() << QString::fromStdString(message);
        });
    });
}

} // namespace

struct RtcPeers::Peer {
    int connectionId = 0;
    std::shared_ptr<rtc::PeerConnection> pc;
    std::shared_ptr<rtc::Track> track;
    std::atomic<bool> connected{false};
};

template<typename F>
void RtcPeers::Dispatch::post(F &&f)
{
    std::lock_guard lock(mutex);
    if (target != nullptr)
        QMetaObject::invokeMethod(target, std::forward<F>(f), Qt::QueuedConnection);
}

RtcPeers::RtcPeers(QObject *parent) : QObject(parent), m_dispatch(std::make_shared<Dispatch>())
{
    initOnce();
    m_dispatch->target = this;
}

RtcPeers::~RtcPeers()
{
    {
        std::lock_guard lock(m_dispatch->mutex);
        m_dispatch->target = nullptr;
    }
    closeAll();
}

void RtcPeers::setPort(quint16 port)
{
    if (port != m_port)
        m_portRefused = false;
    m_port = port;
}

std::shared_ptr<RtcPeers::Peer> RtcPeers::find(int connectionId) const
{
    std::lock_guard lock(m_mutex);
    const auto it = m_peers.find(connectionId);
    return it == m_peers.end() ? nullptr : it->second;
}

void RtcPeers::open(int connectionId)
{
    close(connectionId);
    if (m_port != 0 && !m_portRefused) {
        if (tryOpen(connectionId, true))
            return;
        // Windows reserves ranges of UDP ports (Hyper-V, WSL, Docker), and
        // another program may hold the port: talk still works on any free
        // port where the firewall allows the app.
        m_portRefused = true;
        qCWarning(lcRtc) << "UDP port" << m_port << "is not available; audio uses other ports";
    }
    tryOpen(connectionId, false);
}

bool RtcPeers::tryOpen(int connectionId, bool shared)
{
    rtc::Configuration config;
    if (shared) {
        config.enableIceUdpMux = true;
        config.portRangeBegin = m_port;
        config.portRangeEnd = m_port;
    }
    config.disableAutoNegotiation = true;

    auto peer = std::make_shared<Peer>();
    peer->connectionId = connectionId;
    try {
        peer->pc = std::make_shared<rtc::PeerConnection>(config);
    } catch (const std::exception &e) {
        qCWarning(lcRtc) << "cannot create a connection:" << e.what();
        return false;
    }

    const auto ssrc = QRandomGenerator::global()->generate() | 1U;
    rtc::Description::Audio media("audio", rtc::Description::Direction::SendOnly);
    media.addOpusCodec(kOpusPayloadType, std::string(kOpusProfile));
    media.addSSRC(ssrc, std::string("adventally"), std::string("adventally"), std::string("talk"));
    peer->track = peer->pc->addTrack(media);

    auto rtpConfig = std::make_shared<rtc::RtpPacketizationConfig>(
        ssrc, "adventally", kOpusPayloadType, rtc::OpusRtpPacketizer::DefaultClockRate);
    auto packetizer = std::make_shared<rtc::OpusRtpPacketizer>(rtpConfig);
    packetizer->addToChain(std::make_shared<rtc::RtcpSrReporter>(rtpConfig));
    peer->track->setMediaHandler(packetizer);

    const std::weak_ptr<Peer> weak = peer;
    const auto dispatch = m_dispatch;

    peer->pc->onGatheringStateChange([weak, dispatch](rtc::PeerConnection::GatheringState state) {
        if (state != rtc::PeerConnection::GatheringState::Complete)
            return;
        const auto p = weak.lock();
        if (!p)
            return;
        const auto description = p->pc->localDescription();
        if (!description)
            return;
        const QString sdp = QString::fromStdString(std::string(*description));
        dispatch->post([dispatch, weak, sdp] {
            const auto current = weak.lock();
            if (current && dispatch->target && dispatch->target->find(current->connectionId) == current)
                emit dispatch->target->offer(current->connectionId, sdp);
        });
    });

    peer->pc->onStateChange([weak, dispatch](rtc::PeerConnection::State state) {
        const auto p = weak.lock();
        if (!p)
            return;
        const bool connected = state == rtc::PeerConnection::State::Connected;
        if (p->connected.exchange(connected) == connected)
            return;
        qCInfo(lcRtc) << "remote" << p->connectionId << (connected ? "connected" : "not connected");
        dispatch->post([dispatch, weak, connected] {
            const auto current = weak.lock();
            if (current && dispatch->target && dispatch->target->find(current->connectionId) == current)
                emit dispatch->target->connectedChanged(current->connectionId, connected);
        });
    });

    {
        std::lock_guard lock(m_mutex);
        m_peers[connectionId] = peer;
    }
    try {
        peer->pc->setLocalDescription(rtc::Description::Type::Offer);
    } catch (const std::exception &e) {
        if (shared)
            qCInfo(lcRtc) << "cannot create an offer on the shared port:" << e.what();
        else
            qCWarning(lcRtc) << "cannot create an offer:" << e.what();
        close(connectionId);
        return false;
    }
    return true;
}

void RtcPeers::setAnswer(int connectionId, const QString &sdp)
{
    const auto peer = find(connectionId);
    if (!peer)
        return;
    try {
        peer->pc->setRemoteDescription(rtc::Description(sdp.toStdString(), rtc::Description::Type::Answer));
    } catch (const std::exception &e) {
        qCWarning(lcRtc) << "remote" << connectionId << "sent an unusable answer:" << e.what();
        close(connectionId);
    }
}

void RtcPeers::addCandidate(int connectionId, const QString &candidate, const QString &mid)
{
    const auto peer = find(connectionId);
    if (!peer || candidate.isEmpty())
        return;
    try {
        peer->pc->addRemoteCandidate(rtc::Candidate(candidate.toStdString(), mid.toStdString()));
    } catch (const std::exception &) {
        // mDNS names and other candidates we cannot use: connectivity checks find the address.
    }
}

void RtcPeers::close(int connectionId)
{
    std::shared_ptr<Peer> peer;
    {
        std::lock_guard lock(m_mutex);
        const auto it = m_peers.find(connectionId);
        if (it == m_peers.end())
            return;
        peer = std::move(it->second);
        m_peers.erase(it);
    }
    const bool wasConnected = peer->connected.exchange(false);
    peer->pc->resetCallbacks();
    peer->pc->close();
    if (wasConnected)
        emit connectedChanged(connectionId, false);
}

void RtcPeers::closeAll()
{
    std::vector<int> ids;
    {
        std::lock_guard lock(m_mutex);
        for (const auto &[id, peer] : m_peers)
            ids.push_back(id);
    }
    for (const int id : ids)
        close(id);
}

bool RtcPeers::isConnected(int connectionId) const
{
    const auto peer = find(connectionId);
    return peer && peer->connected.load();
}

std::vector<int> RtcPeers::ids() const
{
    std::lock_guard lock(m_mutex);
    std::vector<int> out;
    for (const auto &[id, peer] : m_peers)
        out.push_back(id);
    return out;
}

int RtcPeers::count() const
{
    std::lock_guard lock(m_mutex);
    return static_cast<int>(m_peers.size());
}

void RtcPeers::sendFrame(const std::vector<int> &connectionIds, const QByteArray &frame, double seconds)
{
    const auto *data = reinterpret_cast<const std::byte *>(frame.constData());
    const rtc::FrameInfo info{std::chrono::duration<double>(seconds)};
    for (const int id : connectionIds) {
        const auto peer = find(id);
        if (!peer || !peer->connected.load() || !peer->track->isOpen())
            continue;
        try {
            peer->track->sendFrame(data, static_cast<std::size_t>(frame.size()), info);
        } catch (const std::exception &e) {
            qCDebug(lcRtc) << "send to" << id << "failed:" << e.what();
        }
    }
}

} // namespace adv
