// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop.h"

#include "logsink.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QClipboard>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMenu>
#include <QSystemTrayIcon>
#include <QUrl>

using namespace Qt::StringLiterals;

Desktop::Desktop(QString dataDir, QObject *parent) : QObject(parent), m_dataDir(std::move(dataDir)) {}

Desktop::~Desktop() = default;

QString Desktop::instanceKey(const QString &configPath)
{
    // Per user and per configuration: tests and a second config can run side by side.
    const QByteArray seed = QDir::homePath().toUtf8() + '\n' + QFileInfo(configPath).absoluteFilePath().toUtf8();
    return u"AdvenTally-"_s + QString::fromLatin1(QCryptographicHash::hash(seed, QCryptographicHash::Sha256).toHex().left(16));
}

bool Desktop::claimSingleInstance(const QString &key)
{
    {
        QLocalSocket probe;
        probe.connectToServer(key);
        if (probe.waitForConnected(500)) {
            probe.write("activate\n");
            probe.waitForBytesWritten(1000);
            probe.disconnectFromServer();
            return false;
        }
    }
    // Nobody answered: a socket file left by a crash must not block us.
    QLocalServer::removeServer(key);
    m_server = std::make_unique<QLocalServer>();
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(key)) {
        qWarning("single instance: cannot listen on %s: %s", qPrintable(key), qPrintable(m_server->errorString()));
        return true; // run anyway
    }
    connect(m_server.get(), &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *s = m_server->nextPendingConnection()) {
            connect(s, &QLocalSocket::readyRead, s, [this, s] {
                if (s->readAll().contains("activate"))
                    emit activateRequested();
                s->disconnectFromServer();
            });
            connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
        }
    });
    return true;
}

bool Desktop::trayAvailable() const
{
    return QSystemTrayIcon::isSystemTrayAvailable();
}

void Desktop::showTrayIcon()
{
    if (!trayAvailable() || m_tray)
        return;
    m_menu = std::make_unique<QMenu>();
    m_menu->addAction(tr("Show AdvenTally"), this, &Desktop::activateRequested);
    m_menu->addSeparator();
    m_menu->addAction(tr("Quit AdvenTally"), this, &Desktop::quitRequested);

    m_tray = std::make_unique<QSystemTrayIcon>(QIcon(u":/icons/adventally.png"_s));
    m_tray->setToolTip(tr("AdvenTally"));
    m_tray->setContextMenu(m_menu.get());
    connect(m_tray.get(), &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
            emit activateRequested();
    });
    m_tray->show();
}

QString Desktop::trayToolTip() const
{
    return m_tray ? m_tray->toolTip() : QString();
}

void Desktop::setTrayToolTip(const QString &text)
{
    if (m_tray && m_tray->toolTip() != text)
        m_tray->setToolTip(text);
}

QString Desktop::logFile() const
{
    return LogSink::logFilePath();
}

void Desktop::openDataFolder() const
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_dataDir));
}

void Desktop::openLogFolder() const
{
    const QString log = LogSink::logFilePath();
    QDesktopServices::openUrl(QUrl::fromLocalFile(log.isEmpty() ? m_dataDir : QFileInfo(log).absolutePath()));
}

void Desktop::notify(const QString &title, const QString &message)
{
    if (m_tray)
        m_tray->showMessage(title, message, QSystemTrayIcon::Information, 5000);
}

void Desktop::copyToClipboard(const QString &text) const
{
    QGuiApplication::clipboard()->setText(text);
}

QString Desktop::recentLog(int lines) const
{
    const QStringList all = LogSink::recentLines();
    return all.mid(std::max<qsizetype>(0, all.size() - lines)).join(u'\n');
}
