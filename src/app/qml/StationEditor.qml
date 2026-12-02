// SPDX-License-Identifier: GPL-3.0-or-later
//
// The settings of one station (or a new one), including which switcher
// inputs it follows; shown beside the list on the Stations screen.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: editor

    required property CoreHost core
    property string uid
    property string color
    /** [{source, input}] being edited. */
    property var bindings: []
    readonly property bool isNew: uid.length === 0
    readonly property int number: numberBox.value
    property bool loading: false
    /** Changed since loaded or saved. */
    property bool dirty: false
    readonly property bool canSave: numberError.length === 0 && (dirty || isNew)

    readonly property string numberError: {
        const n = numberBox.value
        for (let i = 0; i < core.stations.count; ++i) {
            const s = core.stations.at(i)
            if (s.number === n && s.uid !== uid)
                return qsTr("Station %1 already exists.").arg(n)
        }
        return ""
    }

    /** Shows a station's settings; an empty row starts a new one. */
    function openFor(row) {
        loading = true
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
        loading = false
        dirty = false
        if (isNew)
            nameField.forceActiveFocus()
    }
    function revert() {
        openFor(uid.length > 0 ? core.stations.get(uid) : {})
    }
    function save() {
        if (!canSave)
            return
        core.saveStation({
            uid: uid,
            number: numberBox.value,
            name: nameField.text.trim(),
            color: color,
            showOnTally: tallyBox.checked,
            commsEnabled: commsBox.checked,
            bindings: bindings.filter(b => b.source && b.input)
        })
        dirty = false
    }
    onColorChanged: if (!loading) dirty = true
    onBindingsChanged: if (!loading) dirty = true

    function setBinding(i, key, value) {
        if (bindings[i][key] === value)
            return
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

    spacing: 10

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 12
        rowSpacing: 10

        Label { text: qsTr("Number"); color: Theme.textMuted; Layout.preferredWidth: 110 }
        RowLayout {
            SpinBox {
                id: numberBox
                objectName: "numberBox"
                from: 1
                to: 99
                editable: true
                onValueModified: editor.dirty = true
            }
            Label {
                text: editor.numberError
                color: Theme.bad
                visible: text.length > 0
            }
        }

        Label { text: qsTr("Name"); color: Theme.textMuted }
        TextField {
            id: nameField
            objectName: "nameField"
            Layout.fillWidth: true
            maximumLength: 40
            placeholderText: qsTr("Follow switcher: %1").arg(editor.followedName())
            onTextEdited: editor.dirty = true
        }

        Label { text: qsTr("Colour"); color: Theme.textMuted }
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
                    onClicked: editor.color = modelData
                    Accessible.name: modelData.length > 0 ? modelData : qsTr("No colour")
                    background: Rectangle {
                        radius: 13
                        color: swatch.modelData.length > 0 ? swatch.modelData : "transparent"
                        border.width: editor.color === swatch.modelData || swatch.visualFocus ? 3 : 1
                        border.color: editor.color === swatch.modelData || swatch.visualFocus ? Theme.focus : Theme.border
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
            Check {
                id: tallyBox
                objectName: "tallyBox"
                text: qsTr("Show on remotes")
            onToggled: editor.dirty = true
            }
            Check {
                id: commsBox
                objectName: "commsBox"
                text: qsTr("Messages (comms)")
            onToggled: editor.dirty = true
            }
        }
    }

    Label {
        text: qsTr("Follows")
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
        // The list itself (not its length): loading another station rebuilds the rows.
        model: editor.bindings
        delegate: RowLayout {
            id: bindingRow
            required property int index
            readonly property var binding: editor.bindings[index]
            readonly property var inputs: editor.core.inputsOf(binding.source)
            Layout.fillWidth: true
            spacing: 8

            ComboBox {
                Layout.preferredWidth: 200
                model: editor.core.sources
                textRole: "name"
                valueRole: "sourceId"
                currentIndex: editor.sourceIndex(bindingRow.binding.source)
                displayText: currentIndex < 0 ? qsTr("Switcher removed") : currentText
                onActivated: editor.setBinding(bindingRow.index, "source", currentValue)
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
                onActivated: editor.setBinding(bindingRow.index, "input", currentValue)
                onAccepted: {
                    const i = find(editText)
                    editor.setBinding(bindingRow.index, "input", i >= 0 ? bindingRow.inputs[i].key : editText.trim())
                }
                onActiveFocusChanged: if (!activeFocus) accepted()
                Accessible.name: qsTr("Input")
            }
            Button {
                text: qsTr("Remove")
                onClicked: {
                    const b = editor.bindings.slice()
                    b.splice(bindingRow.index, 1)
                    editor.bindings = b
                }
            }
        }
    }

    Button {
        text: qsTr("Add input")
        enabled: editor.core.sources.count > 0
        onClicked: editor.bindings = editor.bindings.concat([{ source: editor.core.sources.at(0).sourceId, input: "" }])
    }
}
