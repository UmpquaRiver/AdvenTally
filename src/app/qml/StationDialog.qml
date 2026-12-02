// SPDX-License-Identifier: GPL-3.0-or-later
//
// Add or edit one station, including which switcher inputs it follows.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog

    required property CoreHost core
    property string uid
    property string color
    /** [{source, input}] being edited. */
    property var bindings: []
    readonly property bool isNew: uid.length === 0

    readonly property string numberError: {
        const n = numberBox.value
        for (let i = 0; i < core.stations.count; ++i) {
            const s = core.stations.at(i)
            if (s.number === n && s.uid !== uid)
                return qsTr("Station %1 already exists.").arg(n)
        }
        return ""
    }

    function openFor(row) {
        uid = row.uid || ""
        numberBox.value = row.number || Math.max(1, core.nextStationNumber())
        nameField.text = row.customName || ""
        color = row.color || ""
        tallyBox.checked = row.showOnTally === undefined ? true : row.showOnTally
        commsBox.checked = row.commsEnabled === undefined ? true : row.commsEnabled
        let b = row.bindings ? row.bindings.slice() : []
        if (isNew && b.length === 0 && core.sources.count > 0)
            b = [{ source: core.sources.at(0).sourceId, input: String(numberBox.value) }]
        bindings = b
        open()
        nameField.forceActiveFocus()
    }
    function setBinding(i, key, value) {
        const b = bindings.slice()
        b[i] = Object.assign({}, b[i])
        b[i][key] = value
        if (key === "source")
            b[i].input = ""
        bindings = b
    }
    function sourceIndex(id) {
        for (let i = 0; i < core.sources.count; ++i)
            if (core.sources.at(i).sourceId === id)
                return i
        return -1
    }
    function followedName() {
        for (const b of bindings) {
            const inputs = core.inputsOf(b.source)
            for (const inp of inputs)
                if (inp.key === b.input)
                    return inp.name
        }
        return qsTr("Camera %1").arg(numberBox.value)
    }

    title: isNew ? qsTr("Add station") : qsTr("Edit station %1").arg(numberBox.value)
    modal: true
    width: 560
    padding: 18
    topPadding: 8
    standardButtons: Dialog.Save | Dialog.Cancel
    Component.onCompleted: standardButton(Dialog.Save).enabled = Qt.binding(() => dialog.numberError.length === 0)

    onAccepted: core.saveStation({
        uid: uid,
        number: numberBox.value,
        name: nameField.text.trim(),
        color: color,
        showOnTally: tallyBox.checked,
        commsEnabled: commsBox.checked,
        bindings: bindings.filter(b => b.source && b.input)
    })

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 12
            rowSpacing: 10

            Label { text: qsTr("Number"); color: Theme.text }
            RowLayout {
                SpinBox {
                    id: numberBox
                    objectName: "numberBox"
                    from: 1
                    to: 99
                    editable: true
                }
                Label {
                    text: dialog.numberError
                    color: Theme.bad
                    visible: text.length > 0
                }
            }

            Label { text: qsTr("Name"); color: Theme.text }
            TextField {
                id: nameField
                objectName: "nameField"
                Layout.fillWidth: true
                maximumLength: 40
                placeholderText: qsTr("Follow switcher: %1").arg(dialog.followedName())
            }

            Label { text: qsTr("Colour"); color: Theme.text }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: [""].concat(Theme.stationColors)
                    delegate: AbstractButton {
                        id: swatch
                        required property string modelData
                        width: 26
                        height: 26
                        focusPolicy: Qt.StrongFocus
                        onClicked: dialog.color = modelData
                        Accessible.name: modelData.length > 0 ? modelData : qsTr("No colour")
                        background: Rectangle {
                            radius: 13
                            color: swatch.modelData.length > 0 ? swatch.modelData : "transparent"
                            border.width: dialog.color === swatch.modelData || swatch.visualFocus ? 3 : 1
                            border.color: dialog.color === swatch.modelData || swatch.visualFocus ? Theme.accent : Theme.border
                            Label {
                                anchors.centerIn: parent
                                visible: swatch.modelData.length === 0
                                text: "∅"
                                color: Theme.textMuted
                            }
                        }
                    }
                }
            }

            Item { width: 1; height: 1 }
            RowLayout {
                CheckBox {
                    id: tallyBox
                    objectName: "tallyBox"
                    text: qsTr("Show on remotes")
                }
                CheckBox {
                    id: commsBox
                    objectName: "commsBox"
                    text: qsTr("Messages (comms)")
                }
            }
        }

        Label {
            text: qsTr("Follows")
            font.weight: Font.DemiBold
            color: Theme.text
            Layout.topMargin: 6
        }
        Label {
            text: qsTr("The station is live when any of these inputs is on program, and in preview when any is on preview.")
            color: Theme.textMuted
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Repeater {
            model: dialog.bindings.length
            delegate: RowLayout {
                id: bindingRow
                required property int index
                readonly property var binding: dialog.bindings[index]
                readonly property var inputs: dialog.core.inputsOf(binding.source)
                Layout.fillWidth: true
                spacing: 8

                ComboBox {
                    Layout.preferredWidth: 200
                    model: dialog.core.sources
                    textRole: "name"
                    valueRole: "sourceId"
                    currentIndex: dialog.sourceIndex(bindingRow.binding.source)
                    displayText: currentIndex < 0 ? qsTr("Switcher removed") : currentText
                    onActivated: dialog.setBinding(bindingRow.index, "source", currentValue)
                    Accessible.name: qsTr("Switcher")
                }
                ComboBox {
                    id: inputBox
                    Layout.fillWidth: true
                    // Inputs as last seen; a number can be typed while the switcher is offline.
                    editable: true
                    model: bindingRow.inputs
                    textRole: "name"
                    valueRole: "key"
                    Component.onCompleted: syncText()
                    function syncText() {
                        const i = indexOfValue(bindingRow.binding.input)
                        currentIndex = i
                        if (i < 0)
                            editText = bindingRow.binding.input
                    }
                    onActivated: dialog.setBinding(bindingRow.index, "input", currentValue)
                    onAccepted: {
                        const i = find(editText)
                        dialog.setBinding(bindingRow.index, "input", i >= 0 ? bindingRow.inputs[i].key : editText.trim())
                    }
                    onActiveFocusChanged: if (!activeFocus) accepted()
                    Accessible.name: qsTr("Input")
                }
                Button {
                    text: qsTr("Remove")
                    onClicked: {
                        const b = dialog.bindings.slice()
                        b.splice(bindingRow.index, 1)
                        dialog.bindings = b
                    }
                }
            }
        }

        Button {
            text: qsTr("Add input")
            enabled: dialog.core.sources.count > 0
            onClicked: dialog.bindings = dialog.bindings.concat([{ source: dialog.core.sources.at(0).sourceId, input: "" }])
        }
    }
}
