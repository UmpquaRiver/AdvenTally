// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtTest
import AdvenTally

Item {
    width: 1100
    height: 700

    LivePage {
        id: page
        anchors.fill: parent
        core: testCore
        active: true
    }

    TestCase {
        name: "Live"
        when: windowShown

        function initTestCase() {
            tryCompare(testCore.stations, "count", 4, 5000)
        }

        function test_selectAndMessageAGroup() {
            const grid = findChild(page, "stationGrid")
            tryVerify(() => grid.itemAtIndex(2) !== null)
            mouseClick(grid.itemAtIndex(2))
            mouseClick(grid.itemAtIndex(0))
            compare(page.selected, [1, 3])
            mouseClick(grid.itemAtIndex(2))
            compare(page.selected, [1])

            page.selectAll()
            compare(page.selected, [1, 2, 3, 4])
            page.selected = [4]

            testCore.clearChat()
            findChild(page, "messageField").text = "Wide shot"
            page.send()
            tryCompare(testCore.chat, "count", 1)
            compare(testCore.chat.at(0).station, 4)
        }

        function test_targetedAndGroupMessages() {
            testCore.clearChat()
            tryCompare(testCore.chat, "count", 0)

            page.selected = []
            page.toggle(2)
            page.toggle(3)
            compare(page.selected, [2, 3])
            compare(page.recipientText(), "2 stations")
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

            page.selected = []
            compare(page.recipientText(), "Everyone")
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

        function test_holdToTalkAndTapToLatch() {
            const talk = findChild(page, "talkButton")
            page.selected = [2]
            // Hold: talks while pressed.
            mousePress(talk)
            tryCompare(testCore, "talking", true)
            wait(400)
            mouseRelease(talk)
            tryCompare(testCore, "talking", false)
            verify(!page.talkLatched)

            // A quick click keeps talking, the next click stops.
            mouseClick(talk)
            compare(testCore.talking, true)
            verify(page.talkLatched)
            // The microphone (a test tone here) moves the level meter.
            tryVerify(() => testCore.talkLevel > 0.1, 3000)
            mouseClick(talk)
            compare(testCore.talking, false)
            verify(!page.talkLatched)
            page.selected = []
        }

        function test_noListenerWarning() {
            page.selected = [1, 3]
            compare(page.noListener, "No audio on: 1 · Camera 1, 3 · Camera 3")
            page.selected = []
            compare(page.noListener, "No remote has audio on")
        }

        function test_tilesSurviveSnapshots() {
            // Snapshots arrive all the time; a tile must be updated, not rebuilt.
            const grid = findChild(page, "stationGrid")
            const before = grid.itemAtIndex(0)
            testCore.sendChat([1], "ping")
            tryVerify(() => testCore.stations.at(0).unacked === 1)
            verify(grid.itemAtIndex(0) === before)
            testCore.clearChat()
        }
    }
}
