// SPDX-License-Identifier: GPL-3.0-or-later
#include "permissionprobe.h"

#include <QCoreApplication>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QPermissions>
#include <QUdpSocket>

using namespace Qt::StringLiterals;

PermissionProbe::PermissionProbe(QObject *parent)
    : QObject(parent)
{
    checkMicrophone(false);
}

void PermissionProbe::run()
{
    checkMicrophone(true);
    probeLocalNetwork();
}

void PermissionProbe::checkMicrophone(bool request)
{
    const QMicrophonePermission permission;
    switch (qApp->checkPermission(permission)) {
    case Qt::PermissionStatus::Granted:
        m_microphone = u"granted"_s;
        break;
    case Qt::PermissionStatus::Denied:
        m_microphone = u"denied"_s;
        break;
    case Qt::PermissionStatus::Undetermined:
        m_microphone = u"not yet asked"_s;
        if (request) {
            m_microphone = u"asking…"_s;
            qApp->requestPermission(permission, this, [this](const QPermission &) { checkMicrophone(false); });
        }
        break;
    }
    emit changed();
}

void PermissionProbe::probeLocalNetwork()
{
    // Send one harmless datagram to the ATEM port on each LAN broadcast address.
    // On macOS the first attempt shows the Local Network prompt; once denied,
    // sends to the LAN fail with "No route to host".
    QUdpSocket socket;
    int attempted = 0;
    int ok = 0;
    QString lastError;
    for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || flags.testFlag(QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol || entry.broadcast().isNull())
                continue;
            ++attempted;
            if (socket.writeDatagram(QByteArray("adventally-probe"), entry.broadcast(), 9910) >= 0)
                ++ok;
            else
                lastError = socket.errorString();
        }
    }
    if (attempted == 0)
        m_localNetwork = u"no LAN interface found"_s;
    else if (ok == attempted)
        m_localNetwork = u"allowed (sent on %1 interface(s))"_s.arg(ok);
    else
        m_localNetwork = u"blocked: %1"_s.arg(lastError);
    emit changed();
}
