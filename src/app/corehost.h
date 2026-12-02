// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core.h"
#include "rowmodel.h"

#include <QObject>
#include <QQmlEngine>
#include <QThread>
#include <QUrl>
#include <QVariantList>

/**
 * Runs adv::Core on its own thread and presents its snapshots to QML.
 *
 * The UI never touches core objects directly. It reads the latest snapshot
 * (delivered by a queued signal) through the row models below, and its
 * commands are queued onto the core thread. Rows are plain maps; their
 * fields are listed next to each model.
 */
class CoreHost : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(CoreHost)
    QML_UNCREATABLE("Created by main.cpp")

    /** uid, number, name, customName, color, tally, showOnTally, commsEnabled,
     *  bindings [{source, input}], bindingText, devices, audioDevices, unacked */
    Q_PROPERTY(RowModel *stations READ stations CONSTANT)
    /** sourceId, type, typeName, name, isEnabled, summary, params, status, detail, inputCount */
    Q_PROPERTY(RowModel *sources READ sources CONSTANT)
    /** connectionId, address, v2, clientId, station, stationName, audioReady, rttMs, connectedAt */
    Q_PROPERTY(RowModel *clients READ clients CONSTANT)
    /** messageId, text, fromOperator, station, stationName, toAll, ackedBy, waitingFor, createdAt */
    Q_PROPERTY(RowModel *chat READ chat CONSTANT)

    Q_PROPERTY(QStringList remoteUrls READ remoteUrls NOTIFY changed)
    Q_PROPERTY(int webPort READ webPort NOTIFY changed)
    Q_PROPERTY(int configuredPort READ configuredPort NOTIFY changed)
    Q_PROPERTY(bool transition READ transition NOTIFY changed)
    Q_PROPERTY(int unackedTotal READ unackedTotal NOTIFY changed)
    Q_PROPERTY(int connectedSources READ connectedSources NOTIFY changed)
    Q_PROPERTY(QString warning READ warning NOTIFY changed)
    Q_PROPERTY(QString startError READ startError NOTIFY changed)

public:
    explicit CoreHost(QObject *parent = nullptr);
    ~CoreHost() override;

    /** Start the core thread. Returns false if the web port could not be opened. */
    bool start(const adv::Core::Options &options);
    /** The latest snapshot (GUI thread). */
    [[nodiscard]] const adv::CoreSnapshot &snapshot() const { return m_snapshot; }

    RowModel *stations() { return &m_stations; }
    RowModel *sources() { return &m_sources; }
    RowModel *clients() { return &m_clients; }
    RowModel *chat() { return &m_chat; }
    [[nodiscard]] QStringList remoteUrls() const { return m_snapshot.remoteUrls; }
    [[nodiscard]] int webPort() const { return m_snapshot.webPort; }
    [[nodiscard]] int configuredPort() const { return m_snapshot.config.webPort; }
    [[nodiscard]] bool transition() const { return m_snapshot.tally.inTransition; }
    [[nodiscard]] int unackedTotal() const { return m_unackedTotal; }
    [[nodiscard]] int connectedSources() const;
    [[nodiscard]] QString warning() const { return m_snapshot.warning; }
    [[nodiscard]] QString startError() const { return m_startError; }

    // ---- Comms --------------------------------------------------------------
    /** targets: station numbers; empty = everyone. */
    Q_INVOKABLE void sendChat(const QVariantList &targets, const QString &text);
    Q_INVOKABLE void clearChat();

    // ---- Stations -----------------------------------------------------------
    /** Add (no uid) or replace a station: {uid, number, name, color, showOnTally, commsEnabled, bindings}. */
    Q_INVOKABLE void saveStation(const QVariantMap &station);
    Q_INVOKABLE void removeStation(const QString &id);
    Q_INVOKABLE void setStationFlags(int number, bool showOnTally, bool commsEnabled);
    /** The lowest unused station number, or 0 if all are taken. */
    Q_INVOKABLE int nextStationNumber() const;
    /** Inputs a station can bind to on a source: [{key, name}] (live, or as last seen). */
    Q_INVOKABLE QVariantList inputsOf(const QString &sourceId) const;

    // ---- Sources ------------------------------------------------------------
    /**
     * Switcher types the admin can add, with the settings each one takes:
     * [{type, name, description, params: [{key, label, kind, defaultValue,
     * min, max, choices: [{value, label}], placeholder, help, showIfKey,
     * showIfValue}]}]. kind: text | host | port | int | password | choice.
     */
    Q_INVOKABLE QVariantList sourceTypes() const;
    /** Add (no sourceId) or replace a source: {sourceId, type, name, isEnabled, params}. */
    Q_INVOKABLE void saveSource(const QVariantMap &source);
    Q_INVOKABLE void removeSource(const QString &id);
    Q_INVOKABLE void restartSources();

    // ---- Devices and settings ----------------------------------------------
    /** station 0: all cameras. */
    Q_INVOKABLE void assignStation(int connectionId, int station);
    Q_INVOKABLE void disconnectClient(int connectionId);
    Q_INVOKABLE void setWebPort(int port);

    /** Write a diagnostics bundle (JSON: versions, config, state, recent log). */
    Q_INVOKABLE bool exportDiagnostics(const QUrl &file);
    Q_INVOKABLE QString diagnosticsFileName() const;

signals:
    void changed();
    /** Something to tell the admin (a refused command, an export result). */
    void notice(const QString &message);

private:
    template <typename F>
    void onCore(F &&f);
    void apply(const adv::CoreSnapshot &snap);
    [[nodiscard]] QString stationLabel(int number) const;

    QThread m_thread;
    QObject *m_context = nullptr; ///< lives on the core thread
    adv::Core *m_core = nullptr;  ///< lives on the core thread
    adv::CoreSnapshot m_snapshot;
    QString m_startError;
    int m_unackedTotal = 0;
    RowModel m_stations;
    RowModel m_sources;
    RowModel m_clients;
    RowModel m_chat;
};
