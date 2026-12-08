// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtTest
import QtWebSockets
import AdvenTally

Item {
    width: 1100
    height: 700

    SettingsPage {
        id: page
        anchors.fill: parent
        core: testCore
        desktop: testDesktop
        appVersion: "test"
    }

    // A v2 remote.
    WebSocket {
        id: remote
        url: "ws://127.0.0.1:" + testCore.webPort + "/"
        onStatusChanged: function (s) {
            if (s === WebSocket.Open)
                sendTextMessage(JSON.stringify({ v: 2, type: "hello", clientId: "qml-test", stationNumber: null }))
        }
    }

    TestCase {
        name: "Settings"
        when: windowShown

        function initTestCase() {
            tryCompare(testCore.stations, "count", 4, 5000)
            verify(testCore.webPort > 0)
        }

        function test_qrCodePerAddress() {
            // One code per network address the phones can use (none on a machine without a LAN).
            const codes = []
            const find = (item) => {
                if (item.objectName === "qrCode")
                    codes.push(item)
                for (let i = 0; i < item.children.length; ++i)
                    find(item.children[i])
            }
            tryVerify(() => { codes.length = 0; find(page); return codes.length === testCore.remoteUrls.length })

            const img = Qt.createQmlObject('import QtQuick; Image { source: "image://qr/" + encodeURIComponent("http://192.0.2.1:8080/"); sourceSize: Qt.size(120, 120) }', page)
            tryCompare(img, "status", Image.Ready)
            // Scaled by whole pixels per module, never above the requested size.
            verify(img.implicitWidth > 60 && img.implicitWidth <= 120)
            compare(img.implicitWidth, img.implicitHeight)
            img.destroy()
        }

        function test_talkKeyCanBeChanged() {
            const ptt = testDesktop.pttKey
            const button = findChild(page, "keyButton")
            ptt.setKey(Qt.Key_Pause, 0)
            mouseClick(button)
            verify(button.capturing)
            verify(ptt.suspended)
            keyClick(Qt.Key_Shift) // modifiers alone are not a key
            verify(button.capturing)
            keyClick(Qt.Key_F9)
            verify(!button.capturing)
            verify(!ptt.suspended)
            compare(ptt.key, Qt.Key_F9)

            // The key works inside the app: down and up.
            let downs = 0
            const onPressed = () => ++downs
            ptt.pressed.connect(onPressed)
            keyPress(Qt.Key_F9)
            verify(ptt.down)
            keyRelease(Qt.Key_F9)
            verify(!ptt.down)
            compare(downs, 1)
            ptt.pressed.disconnect(onPressed)
            ptt.setKey(Qt.Key_Pause, 0)
        }

        function test_remotesAreCounted() {
            remote.active = true
            tryCompare(testCore, "remoteCount", 1, 5000)
            // The remote picks station 3; the Live tile counts it.
            remote.sendTextMessage(JSON.stringify({ v: 2, type: "station", stationNumber: 3 }))
            tryVerify(() => testCore.stations.at(2).devices === 1)
            remote.active = false
            tryCompare(testCore, "remoteCount", 0, 5000)
        }
    }
}
