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
