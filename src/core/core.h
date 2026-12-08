// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "config/appconfig.h"
#include "domain/chat.h"
#include "net/gateway.h"
#include "tally/tallyengine.h"

#include <QHostAddress>
#include <QObject>
#include <QTimer>

#include <memory>

namespace adv {

class ConfigStore;
class MessageService;
class SourceManager;
class TalkService;

/** Everything the admin UI shows, as one immutable value (safe across threads). */
struct CoreSnapshot {
    AppConfig config;           ///< as saved: stations, sources, bindings, port
    TallyView tally;
    QList<SourceState> sources;
    QList<ChatMessage> chat;
    QList<ClientInfo> clients;
    quint16 webPort = 0;
    QStringList remoteUrls; ///< http://<lan-ip>:<port>/ for phones
    QString warning;        ///< e.g. config restored from backup
    bool talking = false;   ///< push-to-talk is on
    QList<int> talkTargets; ///< stations it goes to; empty: everyone
};

/**
 * The AdvenTally core: configuration, sources, tally, chat and the web
 * gateway, with no UI. Owns all state; everything else reads snapshots.
 *
 * Lives on one thread (the "core thread" in the app, the main thread in
 * tests and test mode). Commands are Q_INVOKABLE so the UI can queue them
 * from the GUI thread.
 */
class Core : public QObject {
    Q_OBJECT

public:
    struct Options {
        QString configPath;
        QString chatPath;          ///< empty: chat is not persisted
        QHostAddress listenAddress = QHostAddress::Any;
        std::optional<quint16> port; ///< overrides the configured web port
    };

    explicit Core(Options options, QObject *parent = nullptr);
    ~Core() override;

    /** Load config, start sources, open the web port. */
    bool start(QString *error = nullptr);

    [[nodiscard]] const AppConfig &config() const { return m_config; }
    [[nodiscard]] CoreSnapshot snapshot() const;
    [[nodiscard]] SourceManager &sources() { return *m_sources; }
    [[nodiscard]] quint16 webPort() const { return m_gateway->port(); }
    /** Push-to-talk. Its level and device setters are safe from any thread. */
    [[nodiscard]] TalkService &talk() { return *m_talk; }

    // ---- Commands -------------------------------------------------------
    Q_INVOKABLE void sendChatToAll(const QString &text);
    Q_INVOKABLE void sendChatTo(const QList<int> &stations, const QString &text);
    Q_INVOKABLE void clearChat();

    /** Replace every station (admin "save"). Invalid or duplicate numbers are dropped. */
    Q_INVOKABLE void setStations(const QList<adv::Station> &stations);
    /**
     * Change flags of stations by number, creating any that do not exist
     * yet (bound to the same-numbered input of the first source).
     */
    struct StationFlags {
        int number = 0;
        std::optional<bool> showOnTally;
        std::optional<bool> commsEnabled;
    };
    void updateStationFlags(const QList<StationFlags> &flags);

    /** Add (id not found) or replace (same id) one station. Fails on a duplicate number. */
    void upsertStation(const adv::Station &station);
    void removeStation(const QUuid &id);

    Q_INVOKABLE void setSources(const QList<adv::SourceConfig> &sources);
    /** Add (empty or unknown id: a new "<type>-N" id) or replace one source. */
    void upsertSource(adv::SourceConfig source);
    /** Remove a source and every binding to it. */
    void removeSource(const QString &id);

    /** Change the web remote port now; connected remotes stay on the old port until they reconnect. */
    void setWebPort(quint16 port);

    /** Ask a v2 remote to show a station (nullopt: all cameras). */
    void assignClientStation(int connectionId, std::optional<int> station);
    void disconnectClient(int connectionId);
    /** Stop all sources now (stations show Unknown); config unchanged. */
    Q_INVOKABLE void stopSources();
    /** Reconnect one source now. */
    Q_INVOKABLE void restartSource(const QString &id);

    /** Push-to-talk on or off; `stations` empty: everyone. */
    Q_INVOKABLE void setTalking(bool on, const QList<int> &stations);
    /** Microphone by name (empty: the system default). */
    Q_INVOKABLE void setTalkInput(const QString &deviceName);

signals:
    /** Coalesced: at most one per event-loop pass. */
    void snapshotChanged(const adv::CoreSnapshot &snapshot);
    /** A command was refused (shown to the admin). */
    void commandFailed(const QString &message);

private:
    void onSourceChanged(const QString &id);
    void onInputsChanged(const QString &id);
    void onClientsChanged();
    void sendTalkState();
    void configChanged();
    void publish();
    void schedulePublish();

    Options m_options;
    std::unique_ptr<ConfigStore> m_store;
    AppConfig m_config;
    SourceManager *m_sources;
    MessageService *m_chat;
    Gateway *m_gateway;
    TalkService *m_talk;
    QString m_warning;
    QTimer m_saveTimer;
    QTimer m_publishTimer;
};

/** Non-loopback IPv4 addresses, for "open http://<ip>:<port>/ on your phone". */
[[nodiscard]] QStringList lanIPv4Addresses();

} // namespace adv

Q_DECLARE_METATYPE(adv::CoreSnapshot)
