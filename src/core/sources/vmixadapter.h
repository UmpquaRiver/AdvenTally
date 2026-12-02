// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "adapters/vmix/vmixprotocol.h"
#include "sources/backoff.h"
#include "sources/sourceadapter.h"

#include <QElapsedTimer>
#include <QTimer>

class QTcpSocket;

namespace adv {

/**
 * vMix over its TCP API (port 8099).
 *
 * Params: host, port (default 8099).
 *
 * Tally comes from SUBSCRIBE TALLY, which reports what vMix drives to its
 * own tally lights (overlays included). Inputs come from the XML state and
 * are keyed by vMix's input GUID, so a binding follows its camera when
 * inputs are reordered. The XML is fetched again after every tally change
 * and every few seconds, which also keeps names current.
 */
class VmixAdapter final : public SourceAdapter {
    Q_OBJECT

public:
    explicit VmixAdapter(QObject *parent = nullptr);
    ~VmixAdapter() override;

    [[nodiscard]] SourceCaps caps() const override { return {}; }

    [[nodiscard]] static QList<SourceInput> inputsFor(const vmix::State &state);
    [[nodiscard]] static SourceTally tallyFor(const vmix::State &state, const QList<int> &tally);

    /** Intervals, shortened by tests. */
    struct Timing {
        int heartbeatMs = 2000;
        int deadAfterMs = 6000;
        int xmlRefreshMs = 5000;
        int retryMs = 1000;    ///< first retry; doubles up to maxRetryMs
        int maxRetryMs = 10000;
    };
    void setTiming(Timing t)
    {
        m_timing = t;
        m_backoff.configure(t.retryMs, t.maxRetryMs);
    }

protected:
    void doStart(const QVariantMap &params) override;
    void doStop() override;

private:
    void connectNow();
    void dropConnection(const QString &why);
    void onConnected();
    void onReadyRead();
    void onTick();
    void send(const QByteArray &command);
    void requestXml();
    void publish();

    Timing m_timing;
    Backoff m_backoff{m_timing.retryMs, m_timing.maxRetryMs};
    QString m_host;
    quint16 m_port = vmix::kDefaultPort;
    bool m_running = false;

    QTcpSocket *m_socket = nullptr;
    vmix::StreamParser m_parser;
    QTimer m_tick;
    QTimer m_retry;
    QElapsedTimer m_lastHeard;
    QElapsedTimer m_lastXml;
    QElapsedTimer m_lastPing;
    bool m_xmlPending = false;

    std::optional<vmix::State> m_state;
    QList<int> m_tally;
    bool m_haveTally = false;
    bool m_connected = false;
    QList<SourceInput> m_lastInputs;
    SourceTally m_lastTally;
    bool m_tallySent = false;
};

} // namespace adv
