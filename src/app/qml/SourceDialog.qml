// SPDX-License-Identifier: GPL-3.0-or-later
//
// Add or edit one switcher.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog

    required property CoreHost core
    property string sourceId
    property string type: "atem"
    readonly property bool isNew: sourceId.length === 0
    readonly property var types: core.sourceTypes()

    function openFor(row) {
        sourceId = row.sourceId || ""
        type = row.type || "atem"
        nameField.text = row.name || ""
        enabledBox.checked = row.isEnabled === undefined ? true : row.isEnabled
        hostField.text = row.host || ""
        meBox.currentIndex = row.meIndex || 0
        inputsBox.value = row.simInputs || 8
        for (let i = 0; i < types.length; ++i)
            if (types[i].type === type)
                typeBox.currentIndex = i
        open()
        if (isNew)
            typeBox.forceActiveFocus()
        else
            nameField.forceActiveFocus()
    }

    readonly property bool hostValid: type !== "atem" || hostField.text.trim().length === 0
                                      || /^[A-Za-z0-9.\-:\[\]]+$/.test(hostField.text.trim())

    title: isNew ? qsTr("Add switcher") : qsTr("Edit switcher")
    modal: true
    width: 440
    padding: 18
    topPadding: 8
    standardButtons: Dialog.Save | Dialog.Cancel
    Component.onCompleted: standardButton(Dialog.Save).enabled = Qt.binding(() => dialog.hostValid)

    onAccepted: core.saveSource({
        sourceId: sourceId,
        type: type,
        name: nameField.text.trim(),
        isEnabled: enabledBox.checked,
        host: hostField.text.trim(),
        meIndex: meBox.currentIndex,
        simInputs: inputsBox.value
    })

    GridLayout {
        anchors.fill: parent
        columns: 2
        columnSpacing: 12
        rowSpacing: 10

        Label { text: qsTr("Type"); color: Theme.text }
        ComboBox {
            id: typeBox
            Layout.fillWidth: true
            enabled: dialog.isNew
            model: dialog.types
            textRole: "name"
            onActivated: dialog.type = dialog.types[currentIndex].type
        }

        Label { text: qsTr("Name"); color: Theme.text }
        TextField {
            id: nameField
            objectName: "nameField"
            Layout.fillWidth: true
            placeholderText: dialog.isNew ? qsTr("e.g. Main ATEM") : ""
            maximumLength: 60
        }

        Label { text: qsTr("Address"); color: Theme.text; visible: dialog.type === "atem" }
        TextField {
            id: hostField
            objectName: "hostField"
            visible: dialog.type === "atem"
            Layout.fillWidth: true
            placeholderText: qsTr("IP address, e.g. 192.168.10.240")
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhUrlCharactersOnly
            color: dialog.hostValid ? Theme.text : Theme.bad
        }

        Label { text: qsTr("M/E"); color: Theme.text; visible: dialog.type === "atem" }
        ComboBox {
            id: meBox
            visible: dialog.type === "atem"
            Layout.fillWidth: true
            model: [qsTr("M/E 1"), qsTr("M/E 2"), qsTr("M/E 3"), qsTr("M/E 4")]
        }

        Label { text: qsTr("Inputs"); color: Theme.text; visible: dialog.type === "sim" }
        SpinBox {
            id: inputsBox
            objectName: "inputsBox"
            visible: dialog.type === "sim"
            from: 1
            to: 40
            editable: true
        }

        Item { width: 1; height: 1 }
        CheckBox {
            id: enabledBox
            text: qsTr("Connect to this switcher")
        }

        Label {
            Layout.columnSpan: 2
            Layout.fillWidth: true
            visible: dialog.type === "sim"
            wrapMode: Text.WordWrap
            color: Theme.textMuted
            text: qsTr("The simulator pretends to be a switcher, for trying AdvenTally without hardware.")
        }
    }
}
