// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "domain/source.h"

#include <QObject>
#include <QVariantMap>

#include <memory>

namespace adv {

/** What a source type can report. */
struct SourceCaps {
    bool hasPreview = true;
    bool namesInputs = true;
};

/**
 * Interface every tally source (switcher, OBS, TSL listener, ...) implements.
 *
 * An adapter runs on its own thread (SourceManager moves it there), so a hung
 * or slow source cannot stall anything else. All communication is by queued
 * signals. Contract:
 *
 *  - start() connects and keeps reconnecting by itself until stop().
 *  - tallyChanged() always carries a full snapshot, never a delta.
 *  - When the connection is lost, report Connecting (or Failed); the tally
 *    engine then shows every station bound to this source as Unknown.
 *  - Never throw; never block the thread for long.
 */
class SourceAdapter : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    [[nodiscard]] virtual SourceCaps caps() const = 0;

    /** Called on the adapter thread. */
    Q_INVOKABLE void start(const QVariantMap &params) { doStart(params); }
    /** Called on the adapter thread. */
    Q_INVOKABLE void stop() { doStop(); }
    /** Liveness probe for SourceManager's watchdog. */
    Q_INVOKABLE void ping(quint64 token) { emit pong(token); }

signals:
    void statusChanged(adv::SourceStatus status, const QString &detail);
    void inputsChanged(const QList<adv::SourceInput> &inputs);
    void tallyChanged(const adv::SourceTally &tally);
    void pong(quint64 token);

protected:
    virtual void doStart(const QVariantMap &params) = 0;
    virtual void doStop() = 0;
};

/** An adapter for a registered type (see sourcetypes.h); nullptr if unknown. */
[[nodiscard]] std::unique_ptr<SourceAdapter> createSourceAdapter(const QString &type);

} // namespace adv
