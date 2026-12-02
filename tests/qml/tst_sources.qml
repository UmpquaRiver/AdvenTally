// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtTest
import AdvenTally

Item {
    width: 1100
    height: 700

    SourcesPage {
        id: page
        anchors.fill: parent
        core: testCore
    }

    TestCase {
        name: "Sources"
        when: windowShown

        function initTestCase() {
            tryCompare(testCore.sources, "count", 1)
            tryVerify(() => testCore.sources.at(0).status === "connected", 5000)
            tryCompare(testCore.stations, "count", 4, 5000)
        }

        function test_addDisableRemove() {
            const dialog = findChild(page, "sourceDialog")
            dialog.openFor({})
            dialog.type = "sim"
            findChild(dialog, "nameField").text = "Second sim"
            findChild(dialog, "inputsBox").value = 3
            dialog.accept()
            tryCompare(testCore.sources, "count", 2)
            const added = testCore.sources.at(1)
            compare(added.sourceId, "sim-2")
            compare(added.name, "Second sim")
            compare(added.simInputs, 3)
            tryVerify(() => testCore.sources.at(1).status === "connected", 5000)
            compare(testCore.inputsOf("sim-2").length, 3)

            // Bind a station to both switchers, then remove the second one.
            const st = testCore.stations.at(0)
            testCore.saveStation({ uid: st.uid, number: st.number, name: "", showOnTally: true, commsEnabled: true,
                                   bindings: [{ source: "sim-1", input: "1" }, { source: "sim-2", input: "2" }] })
            tryVerify(() => testCore.stations.at(0).bindings.length === 2)

            const row = testCore.sources.get("sim-2")
            row.isEnabled = false
            testCore.saveSource(row)
            tryVerify(() => testCore.sources.at(1).status === "disabled")

            testCore.removeSource("sim-2")
            tryCompare(testCore.sources, "count", 1)
            tryVerify(() => testCore.stations.at(0).bindings.length === 1)
        }

        function test_atemAddressIsChecked() {
            const dialog = findChild(page, "sourceDialog")
            dialog.openFor({})
            dialog.type = "atem"
            findChild(dialog, "hostField").text = "10.0.0.5; rm -rf"
            verify(!dialog.hostValid)
            findChild(dialog, "hostField").text = "10.1.10.12"
            verify(dialog.hostValid)
            dialog.reject()
        }
    }
}
