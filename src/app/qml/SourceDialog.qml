// SPDX-License-Identifier: GPL-3.0-or-later
//
// Add or edit one switcher. The settings fields come from the type's schema
// (CoreHost.sourceTypes()), so a new source type needs no QML.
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
    readonly property var typeInfo: infoFor(type)
    /** The settings being edited, by key. Replaced (not mutated) on change. */
    property var values: ({})
    /** The fields shown; reassigned to rebuild them. */
    property var fields: []
    property bool loading: false

    function infoFor(t) {
        for (let i = 0; i < types.length; ++i)
            if (types[i].type === t)
                return types[i]
        return { type: t, name: t, description: "", params: [] }
    }
    function defaultsFor(info) {
        const out = {}
        for (const p of info.params)
            out[p.key] = p.defaultValue
        return out
    }
    function selectType(t, params) {
        loading = true
        type = t
        // Not typeInfo: inside onTypeChanged its binding may not have updated yet.
        const info = infoFor(t)
        const v = defaultsFor(info)
        for (const k in params)
            v[k] = params[k]
        values = v
        fields = info.params.slice()
        loading = false
    }
    function setValue(key, value) {
        if (values[key] === value)
            return
        const v = Object.assign({}, values)
        v[key] = value
        values = v
    }
    function shown(p) {
        return !p.showIfKey || String(values[p.showIfKey]) === String(p.showIfValue)
    }
    /** The control editing a setting (tests, accessibility tools). */
    function editorFor(key) {
        const find = (item) => {
            if (item.objectName === "param_" + key)
                return item
            for (let i = 0; i < item.children.length; ++i) {
                const found = find(item.children[i])
                if (found)
                    return found
            }
            return null
        }
        return find(contentItem)
    }
    function hostOk(text) {
        const t = String(text || "").trim()
        return t.length === 0 || /^[A-Za-z0-9.\-:\[\]]+$/.test(t)
    }

    onTypeChanged: if (!loading) selectType(type, {})

    function openFor(row) {
        sourceId = row.sourceId || ""
        nameField.text = row.name || ""
        enabledBox.checked = row.isEnabled === undefined ? true : row.isEnabled
        selectType(row.type || "atem", row.params || {})
        open()
        if (isNew)
            typeBox.forceActiveFocus()
        else
            nameField.forceActiveFocus()
    }

    readonly property bool hostValid: {
        for (const p of fields)
            if (p.kind === "host" && !hostOk(values[p.key]))
                return false
        return true
    }

    title: isNew ? qsTr("Add switcher") : qsTr("Edit switcher")
    modal: true
    width: 480
    padding: 18
    topPadding: 8
    standardButtons: Dialog.Save | Dialog.Cancel
    Component.onCompleted: standardButton(Dialog.Save).enabled = Qt.binding(() => dialog.hostValid)

    onAccepted: {
        // Only the settings this type declares; hidden ones keep their values.
        const params = {}
        for (const p of fields)
            params[p.key] = values[p.key]
        core.saveSource({
            sourceId: sourceId,
            type: type,
            name: nameField.text.trim(),
            isEnabled: enabledBox.checked,
            params: params
        })
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 12
            rowSpacing: 10

            Label { text: qsTr("Type"); color: Theme.text; Layout.preferredWidth: 110 }
            ComboBox {
                id: typeBox
                objectName: "typeBox"
                Layout.fillWidth: true
                enabled: dialog.isNew
                model: dialog.types
                textRole: "name"
                currentIndex: dialog.types.findIndex(t => t.type === dialog.type)
                onActivated: dialog.type = dialog.types[currentIndex].type
            }

            Item { width: 1; height: 1 }
            Label {
                text: dialog.typeInfo.description
                visible: text.length > 0
                color: Theme.textMuted
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Label { text: qsTr("Name"); color: Theme.text }
            TextField {
                id: nameField
                objectName: "nameField"
                Layout.fillWidth: true
                placeholderText: dialog.isNew ? qsTr("e.g. Main %1").arg(dialog.typeInfo.name) : ""
                maximumLength: 60
            }
        }

        Repeater {
            model: dialog.fields
            delegate: ColumnLayout {
                id: field
                required property var modelData
                readonly property var param: modelData
                Layout.fillWidth: true
                visible: dialog.shown(param)
                spacing: 3

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    Label {
                        text: field.param.label
                        color: Theme.text
                        Layout.preferredWidth: 110
                    }
                    TextField {
                        readonly property bool active: ["text", "host", "password"].includes(field.param.kind)
                        visible: active
                        Layout.fillWidth: true
                        objectName: active ? "param_" + field.param.key : ""
                        text: active && dialog.values[field.param.key] !== undefined
                              ? String(dialog.values[field.param.key]) : ""
                        placeholderText: field.param.placeholder
                        echoMode: field.param.kind === "password" ? TextInput.PasswordEchoOnEdit : TextInput.Normal
                        inputMethodHints: field.param.kind === "host"
                                          ? (Qt.ImhNoAutoUppercase | Qt.ImhUrlCharactersOnly) : Qt.ImhNone
                        color: field.param.kind !== "host" || dialog.hostOk(text) ? Theme.text : Theme.bad
                        onTextChanged: if (active) dialog.setValue(field.param.key, text)
                        Accessible.name: field.param.label
                    }
                    SpinBox {
                        readonly property bool active: field.param.kind === "int" || field.param.kind === "port"
                        visible: active
                        objectName: active ? "param_" + field.param.key : ""
                        from: field.param.min
                        to: field.param.max
                        editable: true
                        value: active ? Number(dialog.values[field.param.key]) : 0
                        textFromValue: (v) => String(v)
                        valueFromText: (t) => parseInt(t)
                        onValueChanged: if (active) dialog.setValue(field.param.key, value)
                        Accessible.name: field.param.label
                    }
                    ComboBox {
                        readonly property bool active: field.param.kind === "choice"
                        visible: active
                        Layout.fillWidth: true
                        objectName: active ? "param_" + field.param.key : ""
                        model: active ? field.param.choices : []
                        textRole: "label"
                        currentIndex: {
                            if (!active)
                                return -1
                            const v = String(dialog.values[field.param.key])
                            for (let i = 0; i < field.param.choices.length; ++i)
                                if (String(field.param.choices[i].value) === v)
                                    return i
                            return 0
                        }
                        onActivated: dialog.setValue(field.param.key, field.param.choices[currentIndex].value)
                        Accessible.name: field.param.label
                    }
                    Item { Layout.fillWidth: true; visible: field.param.kind === "int" || field.param.kind === "port" }
                }
                Label {
                    visible: field.param.help.length > 0
                    text: field.param.help
                    color: Theme.textMuted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                    Layout.leftMargin: 122
                }
            }
        }

        CheckBox {
            id: enabledBox
            text: qsTr("Connect to this switcher")
        }
    }
}
