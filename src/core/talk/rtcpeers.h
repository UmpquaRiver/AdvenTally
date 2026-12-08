// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace adv {

/**
 * One receive-only WebRTC connection per web remote that turned audio on
 * (libdatachannel). Each carries one send-only Opus track with its own
 * SSRC, sequence numbers and timestamps; the encoded audio is shared.
 *
 * LAN only: no STUN or TURN. All connections share one UDP port (ICE UDP
 * mux), the same number as the web port, so one firewall rule covers it.
 * The phones' addresses are learned from their connectivity checks, which
 * also works when browsers hide their own address behind mDNS names.
 *
 * Signaling is not trickled: the offer is sent once its candidates are
 * gathered (host candidates only, so that is immediate).
 *
 * open/answer/close and the signals belong to the owner's thread;
 * sendFrame() may be called from any one other thread.
 */
class RtcPeers : public QObject {
    Q_OBJECT

public:
    explicit RtcPeers(QObject *parent = nullptr);
    ~RtcPeers() override;

    /** UDP port for new connections (existing ones keep theirs). */
    void setPort(quint16 port);
    [[nodiscard]] quint16 port() const { return m_port; }

    /** Start (or restart) a connection for this remote; `offer` follows. */
    void open(int connectionId);
    void setAnswer(int connectionId, const QString &sdp);
    void addCandidate(int connectionId, const QString &candidate, const QString &mid);
    void close(int connectionId);
    void closeAll();

    [[nodiscard]] bool isConnected(int connectionId) const;
    [[nodiscard]] int count() const;
    [[nodiscard]] std::vector<int> ids() const;

    /** Send one encoded Opus frame to these remotes. `seconds`: media time of the frame. */
    void sendFrame(const std::vector<int> &connectionIds, const QByteArray &frame, double seconds);

signals:
    void offer(int connectionId, const QString &sdp);
    void connectedChanged(int connectionId, bool connected);

private:
    struct Peer;
    /** Lets libdatachannel's threads post to this object while it exists. */
    struct Dispatch {
        std::mutex mutex;
        RtcPeers *target = nullptr;
        template<typename F> void post(F &&f);
    };

    std::shared_ptr<Peer> find(int connectionId) const;
    /** @param shared true: the UDP port shared by all remotes; false: any free port. */
    bool tryOpen(int connectionId, bool shared);

    std::shared_ptr<Dispatch> m_dispatch;
    quint16 m_port = 8080;
    bool m_portRefused = false; // the system would not give us m_port for UDP
    mutable std::mutex m_mutex;
    std::unordered_map<int, std::shared_ptr<Peer>> m_peers;
};

} // namespace adv
