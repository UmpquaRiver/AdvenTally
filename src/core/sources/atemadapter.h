// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "adapters/atem/atemconnection.h"
#include "sources/sourceadapter.h"

namespace adv {

/**
 * Blackmagic ATEM over UDP 9910.
 *
 * Params: host (IP or name), port (default 9910), meIndex (default 0).
 *
 * Tally for M/E 1 comes from the switcher's own computed tally (TlSr), which
 * already accounts for keyers, DSKs, SuperSource and transitions: exactly
 * what the ATEM drives to its own tally outputs. For other M/Es it falls
 * back to program/preview of that M/E, with preview counted as on air while
 * a transition is running.
 */
class AtemAdapter final : public SourceAdapter {
    Q_OBJECT

public:
    explicit AtemAdapter(QObject *parent = nullptr);

    [[nodiscard]] SourceCaps caps() const override { return {}; }

    /** ATEM inputs AdvenTally offers for binding: external ports and ids 1..40. */
    [[nodiscard]] static QList<SourceInput> bindableInputs(const atem::SwitcherState &state);
    [[nodiscard]] static SourceTally tallyFor(const atem::SwitcherState &state, int meIndex);

protected:
    void doStart(const QVariantMap &params) override;
    void doStop() override;

private:
    void onStatus(atem::AtemConnection::Status status);
    void onState(unsigned changes);
    void publishAll();

    atem::AtemConnection *m_conn;
    int m_meIndex = 0;
    QList<SourceInput> m_lastInputs;
    SourceTally m_lastTally;
    bool m_tallySent = false;
};

} // namespace adv
