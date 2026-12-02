// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtTest
import AdvenTally

Item {
    width: 1100
    height: 700

    CommsPage {
        id: page
        anchors.fill: parent
        core: testCore
        active: true
    }

    TestCase {
        name: "Comms"
        when: windowShown

        function initTestCase() {
            tryCompare(testCore.stations, "count", 4, 5000)
        }

        function test_targetedAndGroupMessages() {
            testCore.clearChat()
            tryCompare(testCore.chat, "count", 0)

            page.toggleTarget(2)
            page.toggleTarget(3)
            compare(page.targets, [2, 3])
            const field = findChild(page, "messageField")
            field.text = "Tighter"
            page.send()
            compare(field.text, "")
            tryCompare(testCore.chat, "count", 2) // one message per station
            compare(testCore.chat.at(0).station, 2)
            compare(testCore.chat.at(0).waitingFor, [2])
            compare(testCore.chat.at(0).toAll, false)
            tryCompare(testCore, "unackedTotal", 2)
            tryVerify(() => testCore.stations.at(1).unacked === 1)

            page.targets = []
            field.text = "Everyone standby"
            page.send()
            tryCompare(testCore.chat, "count", 3)
            const all = testCore.chat.at(2)
            verify(all.toAll)
            compare(all.waitingFor, [1, 2, 3, 4])

            // Blank messages are not sent.
            field.text = "   "
            page.send()
            wait(100)
            compare(testCore.chat.count, 3)

            testCore.clearChat()
            tryCompare(testCore.chat, "count", 0)
            tryCompare(testCore, "unackedTotal", 0)
        }
    }
}
