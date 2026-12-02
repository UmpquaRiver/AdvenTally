// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QQmlEngine>

#include <memory>

class QLocalServer;
class QMenu;
class QSystemTrayIcon;

/**
 * Desktop behaviour around the admin window:
 *  - one running instance per configuration (QLocalServer); starting the app
 *    again brings the existing window to the front instead
 *  - a tray / menu-bar icon, so closing the window keeps tally running
 *  - opening the data and log folders
 */
class Desktop : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Desktop)
    QML_UNCREATABLE("Created by main.cpp")
    Q_PROPERTY(bool trayAvailable READ trayAvailable CONSTANT)
    Q_PROPERTY(QString dataDir READ dataDir CONSTANT)
    Q_PROPERTY(QString logFile READ logFile CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    Q_PROPERTY(QString trayToolTip READ trayToolTip WRITE setTrayToolTip)

public:
    Desktop(QString dataDir, QObject *parent = nullptr);
    ~Desktop() override;

    /**
     * Become the single instance for this key. If another instance already
     * runs, ask it to show its window and return false (the caller exits).
     */
    bool claimSingleInstance(const QString &key);
    /** Show the tray icon (if the desktop has a tray). */
    void showTrayIcon();

    [[nodiscard]] bool trayAvailable() const;
    [[nodiscard]] QString dataDir() const { return m_dataDir; }
    [[nodiscard]] QString logFile() const;
    [[nodiscard]] static QString qtVersion() { return QString::fromLatin1(qVersion()); }
    [[nodiscard]] QString trayToolTip() const;
    void setTrayToolTip(const QString &text);

    Q_INVOKABLE void openDataFolder() const;
    Q_INVOKABLE void openLogFolder() const;
    Q_INVOKABLE void notify(const QString &title, const QString &message);
    Q_INVOKABLE void copyToClipboard(const QString &text) const;
    /** The last lines of the application log. */
    Q_INVOKABLE QString recentLog(int lines = 300) const;

    /** The single-instance server name for a configuration file. */
    static QString instanceKey(const QString &configPath);

signals:
    /** Bring the admin window to the front (tray click, second launch). */
    void activateRequested();
    /** Explicit quit from the tray menu. */
    void quitRequested();

private:
    QString m_dataDir;
    std::unique_ptr<QLocalServer> m_server;
    std::unique_ptr<QSystemTrayIcon> m_tray;
    std::unique_ptr<QMenu> m_menu;
};
