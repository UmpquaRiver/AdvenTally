// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QQmlEngine>

#include "pttkey.h"

#include <memory>

class QLocalServer;
class QMenu;
class QSystemTrayIcon;

/**
 * Desktop behaviour around the admin window:
 *  - one running instance per configuration (QLocalServer); starting the app
 *    again brings the existing window to the front instead
 *  - a tray / menu-bar icon, so closing the window keeps tally running
 *  - the push-to-talk key
 */
class Desktop : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Desktop)
    QML_UNCREATABLE("Created by main.cpp")
    Q_PROPERTY(bool trayAvailable READ trayAvailable CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    Q_PROPERTY(QString trayToolTip READ trayToolTip WRITE setTrayToolTip)
    Q_PROPERTY(PttKey *pttKey READ pttKey CONSTANT)

public:
    explicit Desktop(QObject *parent = nullptr);
    ~Desktop() override;

    /**
     * Become the single instance for this key. If another instance already
     * runs, ask it to show its window and return false (the caller exits).
     */
    bool claimSingleInstance(const QString &key);
    /** Show the tray icon (if the desktop has a tray). */
    void showTrayIcon();

    [[nodiscard]] bool trayAvailable() const;
    [[nodiscard]] static QString qtVersion() { return QString::fromLatin1(qVersion()); }
    [[nodiscard]] QString trayToolTip() const;
    void setTrayToolTip(const QString &text);
    [[nodiscard]] PttKey *pttKey() const { return m_pttKey; }

    Q_INVOKABLE void notify(const QString &title, const QString &message);

    /** The single-instance server name for a configuration file. */
    static QString instanceKey(const QString &configPath);

signals:
    /** Bring the admin window to the front (tray click, second launch). */
    void activateRequested();
    /** Explicit quit from the tray menu. */
    void quitRequested();

private:
    std::unique_ptr<QLocalServer> m_server;
    std::unique_ptr<QSystemTrayIcon> m_tray;
    std::unique_ptr<QMenu> m_menu;
    PttKey *m_pttKey;
};
