// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "domain/source.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>
#include <memory>

class QThread;

namespace adv {

class SourceAdapter;

/**
 * Runs one adapter per enabled source, each on its own thread, and keeps the
 * latest status / inputs / tally of every source.
 *
 * Supervision: every adapter is pinged; one that stops answering is marked
 * Failed (so its stations show Unknown) and restarted on a fresh thread.
 */
class SourceManager : public QObject {
    Q_OBJECT

public:
    static constexpr int kPingIntervalMs = 1000;
    static constexpr int kUnresponsiveMs = 5000;

    using Factory = std::function<std::unique_ptr<SourceAdapter>(const QString &type)>;

    explicit SourceManager(QObject *parent = nullptr);
    ~SourceManager() override;

    /** Replace the adapter factory (tests). Default: createSourceAdapter(). */
    void setFactory(Factory factory) { m_factory = std::move(factory); }

    /** Start, restart or stop adapters so they match this list. */
    void setSources(const QList<SourceConfig> &sources);
    /** Stop every adapter without changing the configuration. */
    void stopAll();
    /** Reconnect one source now (if it is enabled). */
    void restart(const QString &id);

    [[nodiscard]] const QHash<QString, SourceState> &states() const { return m_states; }
    /** The running adapter for a source (lives on another thread!), or nullptr. */
    [[nodiscard]] SourceAdapter *adapter(const QString &sourceId) const;

signals:
    /** Status, inputs or tally of a source changed. */
    void sourceChanged(const QString &sourceId);
    void inputsChanged(const QString &sourceId);

private:
    struct Runner {
        QThread *thread = nullptr;
        QPointer<SourceAdapter> adapter;
        QElapsedTimer lastPong;
        quint64 generation = 0;
        bool unresponsive = false;
    };

    void startRunner(const SourceConfig &config);
    void stopRunner(const QString &id);
    void onWatchdog();
    void setStatus(const QString &id, SourceStatus status, const QString &detail);

    QHash<QString, SourceState> m_states;
    QHash<QString, Runner> m_runners;
    QTimer m_watchdog;
    quint64 m_nextGeneration = 1;
    Factory m_factory;
};

} // namespace adv
