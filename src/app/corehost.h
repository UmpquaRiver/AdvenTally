// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core.h"

#include <QObject>
#include <QQmlEngine>
#include <QThread>
#include <QVariantList>

/**
 * Runs adv::Core on its own thread and presents its snapshots to QML.
 *
 * The UI never touches core objects directly: it reads the latest snapshot
 * (delivered by queued signal) and sends commands that are queued onto the
 * core thread. Phase 2 replaces the debug console with the real admin UI on
 * top of this same boundary.
 */
class CoreHost : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(CoreHost)
    QML_UNCREATABLE("Created by main.cpp")

    Q_PROPERTY(QVariantList stations READ stations NOTIFY changed)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY changed)
    Q_PROPERTY(QVariantList chat READ chat NOTIFY changed)
    Q_PROPERTY(QVariantList clients READ clients NOTIFY changed)
    Q_PROPERTY(QStringList remoteUrls READ remoteUrls NOTIFY changed)
    Q_PROPERTY(bool transition READ transition NOTIFY changed)
    Q_PROPERTY(QString warning READ warning NOTIFY changed)
    Q_PROPERTY(QString startError READ startError CONSTANT)

public:
    explicit CoreHost(QObject *parent = nullptr);
    ~CoreHost() override;

    /** Start the core thread. Returns false if the web port could not be opened. */
    bool start(const adv::Core::Options &options);

    [[nodiscard]] QVariantList stations() const;
    [[nodiscard]] QVariantList sources() const;
    [[nodiscard]] QVariantList chat() const;
    [[nodiscard]] QVariantList clients() const;
    [[nodiscard]] QStringList remoteUrls() const { return m_snapshot.remoteUrls; }
    [[nodiscard]] bool transition() const { return m_snapshot.tally.inTransition; }
    [[nodiscard]] QString warning() const { return m_snapshot.warning; }
    [[nodiscard]] QString startError() const { return m_startError; }

    /** targets: station numbers; empty = everyone. */
    Q_INVOKABLE void sendChat(const QVariantList &targets, const QString &text);
    Q_INVOKABLE void clearChat();
    Q_INVOKABLE void setStationFlags(int number, bool showOnTally, bool commsEnabled);
    /** Point a source at a switcher address (empty disables it). */
    Q_INVOKABLE void setSourceHost(const QString &sourceId, const QString &host);
    Q_INVOKABLE void restartSources();

signals:
    void changed();

private:
    template <typename F>
    void onCore(F &&f);

    QThread m_thread;
    QObject *m_context = nullptr; ///< lives on the core thread
    adv::Core *m_core = nullptr;  ///< lives on the core thread
    adv::CoreSnapshot m_snapshot;
    QString m_startError;
};
