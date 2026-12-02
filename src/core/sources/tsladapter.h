// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "adapters/tsl/tslprotocol.h"
#include "sources/sourceadapter.h"

#include <QHash>
#include <QTimer>

#include <map>
#include <memory>
#include <variant>

class QTcpServer;
class QTcpSocket;
class QUdpSocket;

namespace adv {

/**
 * Listens for TSL UMD 3.1 or 5.0 from any tally sender: vision mixers,
 * routers, Bitfocus Companion, broadcast control systems. AdvenTally plays
 * the part of the under-monitor display: senders send to it.
 *
 * Params:
 *   protocol      "tsl31" | "tsl50"           (default tsl50)
 *   transport     "udp" | "tcp"               (default udp; tcp = senders connect to us)
 *   port          listening port              (default 8900)
 *   programTally  v3.1: tally bit 1..4 that means program (default 1)
 *   previewTally  v3.1: tally bit for preview, 0 = none   (default 2)
 *   lamp          v5.0: "any" | "left" | "text" | "right" (default any);
 *                 red = program, green = preview, amber = both
 *   timeout       seconds of silence before the source counts as lost,
 *                 0 = never (default 0; senders that only send changes
 *                 would otherwise look lost)
 *
 * Every display address a sender mentions becomes an input, named after the
 * display text. Input keys are the address ("3"), or "screen:address" for a
 * v5.0 screen other than 0.
 */
class TslAdapter final : public SourceAdapter {
    Q_OBJECT

public:
    explicit TslAdapter(QObject *parent = nullptr);
    ~TslAdapter() override;

    [[nodiscard]] SourceCaps caps() const override { return {}; }

    struct Mapping {
        int version = 5;
        int programTally = 1; ///< v3.1, 1..4
        int previewTally = 2; ///< v3.1, 0..4
        QString lamp = QStringLiteral("any");
    };
    /** Program/preview for one display update under a mapping. */
    [[nodiscard]] static SourceTally::Flags flagsFor(const tsl::DisplayUpdate &u, const Mapping &m);

protected:
    void doStart(const QVariantMap &params) override;
    void doStop() override;

private:
    struct Display {
        QString name;
        SourceTally::Flags flags;
    };
    using DecoderVariant = std::variant<tsl::V31StreamDecoder, tsl::V50StreamDecoder>;

    void closeAll();
    void readDatagrams();
    void acceptConnections();
    void handle(const QList<tsl::DisplayUpdate> &updates, const QString &from);
    void apply(const tsl::DisplayUpdate &u, QList<QString> &added, bool &namesChanged);
    void publish(bool inputsDirty);
    void updateStatus();
    [[nodiscard]] QString listeningText() const;

    Mapping m_mapping;
    bool m_tcp = false;
    quint16 m_port = 0;
    int m_timeoutSec = 0;

    QUdpSocket *m_udp = nullptr;
    QTcpServer *m_server = nullptr;
    QHash<QTcpSocket *, std::shared_ptr<DecoderVariant>> m_clients;
    QTimer m_silence;

    /** (screen, index) → display; ordered for a stable input list. */
    std::map<std::pair<quint16, quint16>, Display> m_displays;
    QList<SourceInput> m_lastInputs;
    SourceTally m_lastTally;
    bool m_tallySent = false;
    bool m_heard = false;
    bool m_silent = false;
    QString m_lastSender;
    bool m_statusSent = false;
    SourceStatus m_lastStatus = SourceStatus::Disabled;
    QString m_lastDetail;
};

} // namespace adv
