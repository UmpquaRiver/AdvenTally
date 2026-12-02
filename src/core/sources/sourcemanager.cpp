// SPDX-License-Identifier: GPL-3.0-or-later
#include "sources/sourcemanager.h"

#include "sources/sourceadapter.h"

#include <QLoggingCategory>
#include <QSet>
#include <QThread>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcSources, "adventally.sources")

namespace adv {

SourceManager::SourceManager(QObject *parent) : QObject(parent), m_watchdog(this)
{
    m_watchdog.setInterval(kPingIntervalMs);
    connect(&m_watchdog, &QTimer::timeout, this, &SourceManager::onWatchdog);
    m_watchdog.start();
}

SourceManager::~SourceManager()
{
    const auto ids = m_runners.keys();
    for (const auto &id : ids)
        stopRunner(id);
}

SourceAdapter *SourceManager::adapter(const QString &sourceId) const
{
    const auto it = m_runners.constFind(sourceId);
    return it == m_runners.cend() ? nullptr : it->adapter.data();
}

void SourceManager::setSources(const QList<SourceConfig> &sources)
{
    QSet<QString> wanted;
    for (const auto &cfg : sources) {
        wanted.insert(cfg.id);
        auto &state = m_states[cfg.id];
        const bool changed = !(state.config == cfg);
        const bool running = m_runners.contains(cfg.id);
        state.config = cfg;

        if (!cfg.enabled) {
            if (running)
                stopRunner(cfg.id);
            setStatus(cfg.id, SourceStatus::Disabled, QString());
            continue;
        }
        if (running && !changed)
            continue;
        if (running)
            stopRunner(cfg.id);
        startRunner(cfg);
    }

    const auto known = m_states.keys();
    for (const auto &id : known) {
        if (wanted.contains(id))
            continue;
        stopRunner(id);
        m_states.remove(id);
        emit sourceChanged(id);
    }
}

void SourceManager::stopAll()
{
    const auto ids = m_runners.keys();
    for (const auto &id : ids) {
        stopRunner(id);
        setStatus(id, SourceStatus::Disabled, u"Stopped"_s);
    }
}

void SourceManager::restart(const QString &id)
{
    const auto it = m_states.constFind(id);
    if (it == m_states.cend() || !it->config.enabled)
        return;
    const SourceConfig config = it->config;
    stopRunner(id);
    startRunner(config);
}

void SourceManager::startRunner(const SourceConfig &config)
{
    auto adapter = m_factory ? m_factory(config.type) : createSourceAdapter(config.type);
    if (!adapter) {
        setStatus(config.id, SourceStatus::Failed, u"Unknown source type \"%1\""_s.arg(config.type));
        return;
    }

    Runner r;
    r.generation = m_nextGeneration++;
    r.thread = new QThread(this);
    r.thread->setObjectName(u"source:%1"_s.arg(config.id));
    r.adapter = adapter.release();
    r.adapter->moveToThread(r.thread);
    connect(r.thread, &QThread::finished, r.adapter.data(), &QObject::deleteLater);

    const QString id = config.id;
    const quint64 gen = r.generation;
    // Every signal is tagged with the runner generation, so late signals from
    // an adapter that has since been replaced are ignored.
    auto current = [this, id, gen] {
        const auto it = m_runners.constFind(id);
        return it != m_runners.cend() && it->generation == gen;
    };
    connect(r.adapter, &SourceAdapter::statusChanged, this,
            [this, id, current](SourceStatus status, const QString &detail) {
                if (!current())
                    return;
                auto &runner = m_runners[id];
                if (runner.unresponsive)
                    return; // stays Failed until the restart
                setStatus(id, status, detail);
            });
    connect(r.adapter, &SourceAdapter::inputsChanged, this,
            [this, id, current](const QList<SourceInput> &inputs) {
                if (!current())
                    return;
                auto &state = m_states[id];
                if (state.inputs == inputs)
                    return;
                state.inputs = inputs;
                emit inputsChanged(id);
                emit sourceChanged(id);
            });
    connect(r.adapter, &SourceAdapter::tallyChanged, this,
            [this, id, current](const SourceTally &tally) {
                if (!current())
                    return;
                auto &state = m_states[id];
                if (state.tally == tally)
                    return;
                state.tally = tally;
                emit sourceChanged(id);
            });
    connect(r.adapter, &SourceAdapter::pong, this, [this, id, current](quint64) {
        if (current())
            m_runners[id].lastPong.restart();
    });

    r.lastPong.start();
    r.thread->start();
    m_runners.insert(id, r);
    setStatus(id, SourceStatus::Connecting, QString());
    QMetaObject::invokeMethod(r.adapter, "start", Qt::QueuedConnection, Q_ARG(QVariantMap, config.params));
}

void SourceManager::stopRunner(const QString &id)
{
    auto it = m_runners.find(id);
    if (it == m_runners.end())
        return;
    Runner r = *it;
    m_runners.erase(it);

    if (r.adapter)
        QMetaObject::invokeMethod(r.adapter, "stop", Qt::QueuedConnection);
    r.thread->quit();
    if (!r.unresponsive && r.thread->wait(3000)) {
        delete r.thread;
        return;
    }
    // A hung adapter cannot be stopped safely. Leave its thread to finish on
    // its own (and clean up after itself) rather than block the core.
    qCWarning(lcSources) << "source" << id << "did not stop in time; abandoning its thread";
    r.thread->setParent(nullptr);
    connect(r.thread, &QThread::finished, r.thread, &QObject::deleteLater);
}

void SourceManager::onWatchdog()
{
    const auto ids = m_runners.keys();
    for (const auto &id : ids) {
        auto &r = m_runners[id];
        if (!r.unresponsive && r.lastPong.elapsed() > kUnresponsiveMs) {
            qCWarning(lcSources) << "source" << id << "is not responding; restarting it";
            r.unresponsive = true;
            setStatus(id, SourceStatus::Failed, u"Adapter not responding"_s);
            const SourceConfig cfg = m_states.value(id).config;
            stopRunner(id);
            startRunner(cfg);
            continue;
        }
        if (r.adapter)
            QMetaObject::invokeMethod(r.adapter, "ping", Qt::QueuedConnection, Q_ARG(quint64, r.generation));
    }
}

void SourceManager::setStatus(const QString &id, SourceStatus status, const QString &detail)
{
    auto &state = m_states[id];
    if (state.status == status && state.detail == detail)
        return;
    state.status = status;
    state.detail = detail;
    if (status != SourceStatus::Connected)
        state.tally = {};
    emit sourceChanged(id);
}

} // namespace adv
