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
            dialog.editorFor("inputs").value = 3
            dialog.accept()
            tryCompare(testCore.sources, "count", 2)
            const added = testCore.sources.at(1)
            compare(added.sourceId, "sim-2")
            compare(added.name, "Second sim")
            compare(added.params.inputs, 3)
            compare(added.summary, "3 inputs")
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
            dialog.editorFor("host").text = "10.0.0.5; rm -rf"
            verify(!dialog.hostValid)
            dialog.editorFor("host").text = "10.1.10.12"
            verify(dialog.hostValid)
            dialog.reject()
        }

        function test_everyTypeIsOffered() {
            const types = testCore.sourceTypes().map(t => t.type)
            compare(types, ["atem", "vmix", "obs", "tsl", "sim"])
        }

        function test_fieldsFollowTheSchema() {
            const dialog = findChild(page, "sourceDialog")
            dialog.openFor({})
            dialog.type = "tsl"
            compare(findChild(dialog, "typeBox").currentText, "TSL UMD listener")
            // TSL 5.0 by default: lamp choice shown, v3.1 tally bits hidden.
            compare(dialog.values.protocol, "tsl50")
            compare(dialog.values.port, 8900)
            tryVerify(() => dialog.editorFor("lamp") !== null && dialog.editorFor("lamp").visible)
            const programField = dialog.editorFor("programTally")
            verify(programField !== null)
            verify(!programField.parent.parent.visible)
            dialog.setValue("protocol", "tsl31")
            verify(programField.parent.parent.visible)
            verify(!dialog.editorFor("lamp").parent.parent.visible)

            dialog.editorFor("port").value = 39100
            findChild(dialog, "nameField").text = "Router"
            dialog.accept()
            tryVerify(() => testCore.sources.get("tsl-1") !== undefined && testCore.sources.get("tsl-1").sourceId === "tsl-1")
            const row = testCore.sources.get("tsl-1")
            compare(row.params.protocol, "tsl31")
            compare(row.params.port, 39100)
            compare(row.params.programTally, 1)
            compare(row.summary, "TSL 3.1 · UDP 39100")
            tryVerify(() => testCore.sources.get("tsl-1").status === "connecting", 5000)

            // Editing keeps the settings.
            dialog.openFor(testCore.sources.get("tsl-1"))
            compare(dialog.values.port, 39100)
            compare(dialog.editorFor("port").value, 39100)
            dialog.reject()
            testCore.removeSource("tsl-1")
            tryCompare(testCore.sources, "count", 1)
        }
    }
}
