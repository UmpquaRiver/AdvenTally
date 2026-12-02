// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtTest
import QtWebSockets
import AdvenTally

Item {
    width: 1100
    height: 700

    DevicesPage {
        id: page
        anchors.fill: parent
        core: testCore
        desktop: testDesktop
    }

    // A v2 remote.
    WebSocket {
        id: remote
        property var received: []
        url: "ws://127.0.0.1:" + testCore.webPort + "/"
        onStatusChanged: function (s) {
            if (s === WebSocket.Open)
                sendTextMessage(JSON.stringify({ v: 2, type: "hello", clientId: "qml-test", stationNumber: null }))
        }
        onTextMessageReceived: (message) => received = received.concat([JSON.parse(message)])
    }

    TestCase {
        name: "Devices"
        when: windowShown

        function initTestCase() {
            tryCompare(testCore.stations, "count", 4, 5000)
            verify(testCore.webPort > 0)
            verify(testCore.remoteUrls.length >= 0)
        }

        function test_assignAndDisconnect() {
            remote.active = true
            tryCompare(testCore.clients, "count", 1, 5000)
            tryVerify(() => testCore.clients.at(0).v2)
            const id = testCore.clients.at(0).connectionId

            testCore.assignStation(id, 3)
            tryVerify(() => remote.received.some(m => m.type === "station.assign" && m.stationNumber === 3))
            // The remote confirms; the admin then shows it on station 3.
            remote.sendTextMessage(JSON.stringify({ v: 2, type: "station", stationNumber: 3 }))
            tryVerify(() => testCore.clients.at(0).station === 3)
            tryVerify(() => testCore.stations.at(2).devices === 1)

            testCore.disconnectClient(id)
            tryCompare(testCore.clients, "count", 0)
            tryVerify(() => remote.received.some(m => m.type === "kicked"))
            tryCompare(remote, "status", WebSocket.Closed, 5000)
        }

        function test_qrCode() {
            const img = Qt.createQmlObject('import QtQuick; Image { source: "image://qr/" + encodeURIComponent("http://192.0.2.1:8080/"); sourceSize: Qt.size(120, 120) }', page)
            tryCompare(img, "status", Image.Ready)
            // Scaled by whole pixels per module, never above the requested size.
            verify(img.implicitWidth > 60 && img.implicitWidth <= 120)
            compare(img.implicitWidth, img.implicitHeight)
            img.destroy()
        }
    }
}
