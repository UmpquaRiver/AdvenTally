// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

/**
 * Phase 0 spike (c): request the two OS permissions AdvenTally will need,
 * so we can check that macOS keeps them across app updates.
 *
 *  - Microphone     (admin push-to-talk)   -> QMicrophonePermission
 *  - Local Network  (switchers + remotes)  -> a UDP datagram to the LAN
 *                                             makes macOS show its prompt
 */
class PermissionProbe : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString microphone READ microphone NOTIFY changed)
    Q_PROPERTY(QString localNetwork READ localNetwork NOTIFY changed)

public:
    explicit PermissionProbe(QObject *parent = nullptr);

    QString microphone() const { return m_microphone; }
    QString localNetwork() const { return m_localNetwork; }

    /** Check status; ask the OS if not yet decided. */
    Q_INVOKABLE void run();

signals:
    void changed();

private:
    void checkMicrophone(bool request);
    void probeLocalNetwork();

    QString m_microphone = QStringLiteral("not checked");
    QString m_localNetwork = QStringLiteral("not checked");
};
