// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "adapters/obs/obsmodel.h"
#include "sources/backoff.h"
#include "sources/sourceadapter.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QSet>
#include <QTimer>

#include <functional>

class QWebSocket;

namespace adv {

/**
 * OBS Studio through obs-websocket v5 (built into OBS 28 and later).
 *
 * Params: host, port (default 4455), password.
 *
 * Inputs are OBS scenes ("scene:Interview") and sources ("source:Camera 2").
 * A scene is on air while it is the program scene; a source is on air while
 * it is visible in the program scene, through nested scenes and groups.
 * Preview works the same in studio mode. During a transition both the old
 * and the new program scene count as on air.
 */
class ObsAdapter final : public SourceAdapter {
    Q_OBJECT

public:
    explicit ObsAdapter(QObject *parent = nullptr);
    ~ObsAdapter() override;

    [[nodiscard]] SourceCaps caps() const override { return {}; }

    struct Timing {
        int pingMs = 2000;
        int deadAfterMs = 6000;
        int retryMs = 1000;    ///< first retry; doubles up to maxRetryMs
        int maxRetryMs = 10000;
        int authRetryMs = 10000;
        int refreshDebounceMs = 150;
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
    using Handler = std::function<void(bool ok, const QJsonObject &data)>;

    void connectNow();
    enum class Retry { No, Backoff, Slowly };
    void dropConnection(SourceStatus status, const QString &why, Retry retry);
    void onMessage(const QString &text);
    void onHello(const QJsonObject &d);
    void onEvent(const QString &type, const QJsonObject &data);
    void request(const QString &type, const QJsonObject &data, Handler handler);
    void refresh();
    void fetchItems(int generation, const QString &name, bool group);
    void finishFetch(int generation);
    void transitionStarted();
    void publish();

    Timing m_timing;
    Backoff m_backoff{m_timing.retryMs, m_timing.maxRetryMs};
    QString m_host;
    quint16 m_port = obs::kDefaultPort;
    QString m_password;
    bool m_running = false;

    QWebSocket *m_socket = nullptr;
    QTimer m_tick;
    QTimer m_retry;
    QTimer m_refreshSoon;
    QTimer m_fadeDone;
    QElapsedTimer m_lastHeard;
    QString m_obsVersion;

    int m_nextRequest = 0;
    QHash<QString, Handler> m_pending;

    int m_generation = 0;
    int m_outstanding = 0;
    obs::Model m_building;
    QSet<QString> m_requested;
    int m_transitionMs = 0;

    obs::Model m_model;
    bool m_ready = false;
    QList<SourceInput> m_lastInputs;
    SourceTally m_lastTally;
    bool m_tallySent = false;
};

} // namespace adv
