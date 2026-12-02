// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtTest
import AdvenTally

Item {
    width: 1100
    height: 700

    StationsPage {
        id: page
        anchors.fill: parent
        core: testCore
    }

    TestCase {
        name: "Stations"
        when: windowShown

        function initTestCase() {
            // The simulator's four inputs seed four stations on first connect.
            // (Rows from at()/get() are copies: poll with tryVerify, not tryCompare.)
            tryCompare(testCore.stations, "count", 4, 5000)
        }

        function test_tallyFollowsTheSimulator() {
            tryVerify(() => testCore.stations.at(0).tally === "program")
            compare(testCore.stations.at(1).tally, "preview")
            compare(testCore.stations.at(2).tally, "off")
            compare(testCore.stations.at(0).bindingText, "Studio sim › Camera 1")
        }

        function test_addEditDelete() {
            const dialog = findChild(page, "stationDialog")
            dialog.openFor({})
            const number = findChild(dialog, "numberBox")
            compare(number.value, 5) // the next free number
            findChild(dialog, "nameField").text = "Crane"
            dialog.color = "#43a047"
            dialog.accept()
            tryCompare(testCore.stations, "count", 5)
            const added = testCore.stations.at(4)
            compare(added.number, 5)
            compare(added.name, "Crane")
            compare(added.customName, "Crane")
            compare(added.color, "#43a047")
            compare(added.bindings.length, 1)
            compare(added.bindings[0].source, "sim-1")
            compare(added.bindings[0].input, "5")

            // A number another station has is refused before saving.
            dialog.openFor(testCore.stations.get(added.uid))
            number.value = 2
            verify(dialog.numberError.length > 0)
            verify(!dialog.standardButton(Dialog.Save).enabled)
            number.value = 7
            verify(dialog.standardButton(Dialog.Save).enabled)
            findChild(dialog, "nameField").text = ""
            dialog.accept()
            tryVerify(() => testCore.stations.at(4).number === 7)
            compare(testCore.stations.at(4).uid, added.uid)
            compare(testCore.stations.at(4).customName, "")
            compare(testCore.stations.at(4).name, "Camera 7") // follows input 5, which the simulator lacks

            testCore.removeStation(added.uid)
            tryCompare(testCore.stations, "count", 4)
        }

        function test_flags() {
            testCore.setStationFlags(2, false, false)
            tryVerify(() => !testCore.stations.at(1).showOnTally && !testCore.stations.at(1).commsEnabled)
            testCore.setStationFlags(2, true, true)
            tryVerify(() => testCore.stations.at(1).showOnTally && testCore.stations.at(1).commsEnabled)
        }
    }
}
