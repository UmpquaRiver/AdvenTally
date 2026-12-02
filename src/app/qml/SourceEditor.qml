// SPDX-License-Identifier: GPL-3.0-or-later
//
// The settings of one switcher (or a new one), shown beside the list on the
// Switchers screen. The fields come from the type's schema
// (CoreHost.sourceTypes()), so a new source type needs no QML.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: editor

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
    /** Changed since loaded or saved. */
    property bool dirty: false
    readonly property bool canSave: hostValid && (dirty || isNew)
    /** The switcher's live row from the list (status, detail, inputCount), for the Status line. */
    property var liveRow: null

    signal reconnectClicked()

    function infoFor(t) {
        for (let i = 0; i < types.length; ++i)
            if (types[i].type === t)
                return types[i]
        return { type: t, name: t, params: [] }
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
        dirty = isNew
    }
    function setValue(key, value) {
        if (values[key] === value)
            return
        const v = Object.assign({}, values)
        v[key] = value
        values = v
        if (!loading)
            dirty = true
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
        return find(editor)
    }
    function hostOk(text) {
        const t = String(text || "").trim()
        return t.length === 0 || /^[A-Za-z0-9.\-:\[\]]+$/.test(t)
    }

    onTypeChanged: if (!loading) selectType(type, {})

    /** Shows a switcher's settings; an empty row starts a new one. */
    function openFor(row) {
        loading = true
        sourceId = row.sourceId || ""
        nameField.text = row.name || ""
        enabledBox.checked = row.isEnabled === undefined ? true : row.isEnabled
        loading = false
        selectType(row.type || "atem", row.params || {})
        if (isNew)
            typeBox.forceActiveFocus()
    }
    readonly property bool hostValid: {
        for (const p of fields)
            if (p.kind === "host" && !hostOk(values[p.key]))
                return false
        return true
    }

    function save() {
        if (!canSave)
            return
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
        dirty = false
    }

    spacing: 10

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 12
        rowSpacing: 10

        Label {
            visible: !editor.isNew && editor.liveRow !== null
            text: qsTr("Status")
            color: Theme.textMuted
        }
        RowLayout {
            visible: !editor.isNew && editor.liveRow !== null
            Layout.fillWidth: true
            spacing: 8
            StatusDot {
                dotColor: editor.liveRow && editor.liveRow.isEnabled
                          ? Theme.statusColor(editor.liveRow.status) : Theme.idle
            }
            Label {
                readonly property var r: editor.liveRow
                text: !r ? ""
                    : !r.isEnabled ? qsTr("Off")
                    : r.status === "connected" ? (r.inputCount === 1 ? qsTr("Connected · 1 input") : qsTr("Connected · %1 inputs").arg(r.inputCount))
                    : r.detail.length > 0 ? Theme.statusLabel(r.status) + " · " + r.detail
                    : Theme.statusLabel(r.status)
                color: r && r.isEnabled && r.status === "failed" ? Theme.bad : Theme.text
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Button {
                text: qsTr("Reconnect")
                enabled: editor.liveRow !== null && editor.liveRow.isEnabled
                onClicked: editor.reconnectClicked()
            }
        }

        Label { text: qsTr("Type"); color: Theme.textMuted; Layout.preferredWidth: 110 }
        // The type is chosen when adding; after that it is fixed.
        Label {
            visible: !editor.isNew
            text: editor.typeInfo.name
            color: Theme.text
            Layout.fillWidth: true
        }
        ComboBox {
            id: typeBox
            objectName: "typeBox"
            Layout.fillWidth: true
            visible: editor.isNew
            model: editor.types
            textRole: "name"
            currentIndex: editor.types.findIndex(t => t.type === editor.type)
            onActivated: editor.type = editor.types[currentIndex].type
        }

        Label { text: qsTr("Name"); color: Theme.textMuted }
        TextField {
            id: nameField
            objectName: "nameField"
            Layout.fillWidth: true
            placeholderText: editor.isNew ? qsTr("e.g. Main %1").arg(editor.typeInfo.name) : ""
            maximumLength: 60
        }
    }

    Repeater {
        model: editor.fields
        delegate: ColumnLayout {
            id: field
            required property var modelData
            readonly property var param: modelData
            Layout.fillWidth: true
            visible: editor.shown(param)
            spacing: 3

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Label {
                    text: field.param.label
                    color: Theme.textMuted
                    Layout.preferredWidth: 110
                }
                TextField {
                    readonly property bool active: ["text", "host", "password"].includes(field.param.kind)
                    visible: active
                    Layout.fillWidth: true
                    objectName: active ? "param_" + field.param.key : ""
                    text: active && editor.values[field.param.key] !== undefined
                          ? String(editor.values[field.param.key]) : ""
                    placeholderText: field.param.placeholder
                    echoMode: field.param.kind === "password" ? TextInput.PasswordEchoOnEdit : TextInput.Normal
                    inputMethodHints: field.param.kind === "host"
                                      ? (Qt.ImhNoAutoUppercase | Qt.ImhUrlCharactersOnly) : Qt.ImhNone
                    color: field.param.kind !== "host" || editor.hostOk(text) ? Theme.text : Theme.bad
                    onTextChanged: if (active) editor.setValue(field.param.key, text)
                    Accessible.name: field.param.label
                }
                SpinBox {
                    readonly property bool active: field.param.kind === "int" || field.param.kind === "port"
                    visible: active
                    objectName: active ? "param_" + field.param.key : ""
                    from: field.param.min
                    to: field.param.max
                    editable: true
                    value: active ? Number(editor.values[field.param.key]) : 0
                    textFromValue: (v) => String(v)
                    valueFromText: (t) => parseInt(t)
                    // Only what the user changes: a value clamped while the field is built must not count.
                    onValueModified: if (active) editor.setValue(field.param.key, value)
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
                        const v = String(editor.values[field.param.key])
                        for (let i = 0; i < field.param.choices.length; ++i)
                            if (String(field.param.choices[i].value) === v)
                                return i
                        return 0
                    }
                    onActivated: editor.setValue(field.param.key, field.param.choices[currentIndex].value)
                    Accessible.name: field.param.label
                }
                Item { Layout.fillWidth: true; visible: field.param.kind === "int" || field.param.kind === "port" }
            }
        }
    }

    Check {
        id: enabledBox
        Layout.leftMargin: 118
        text: qsTr("Connect to this switcher")
        onToggled: editor.dirty = true
    }
}
