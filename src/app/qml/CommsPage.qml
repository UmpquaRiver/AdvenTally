// SPDX-License-Identifier: GPL-3.0-or-later
//
// Comms: the message history with acknowledgements, and a composer that can
// address everyone or any set of stations.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Page {
    id: page

    required property CoreHost core
    property bool active

    /** Target station numbers; empty means everyone. */
    property var targets: []

    function toggleTarget(n) {
        const t = targets.slice()
        const i = t.indexOf(n)
        if (i >= 0) t.splice(i, 1)
        else t.push(n)
        t.sort((a, b) => a - b)
        targets = t
    }
    function send() {
        const text = input.text.trim()
        if (text.length === 0)
            return
        core.sendChat(targets, text)
        input.clear()
    }
    function timeOf(d) { return Qt.formatTime(d, "hh:mm") }

    background: Rectangle { color: Theme.window }
    padding: Theme.pad

    Shortcut {
        enabled: page.active
        sequence: "Ctrl+L"
        onActivated: input.forceActiveFocus()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        PageHeader {
            Layout.fillWidth: true
            title: qsTr("Comms")
            subtitle: page.core.unackedTotal > 0
                      ? qsTr("%n message(s) waiting for acknowledgement.", "", page.core.unackedTotal)
                      : qsTr("Operators see messages on their remote and tap to acknowledge.")
            Button {
                text: qsTr("Clear history…")
                enabled: page.core.chat.count > 0
                onClicked: confirmClear.open()
            }
        }

        // ---- History ----
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Theme.radius
            color: Theme.surface
            border.color: Theme.border

            Label {
                anchors.centerIn: parent
                visible: page.core.chat.count === 0
                text: qsTr("No messages yet.")
                color: Theme.textMuted
            }

            ListView {
                id: history
                anchors.fill: parent
                anchors.margins: 12
                clip: true
                spacing: 10
                model: page.core.chat
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                onCountChanged: Qt.callLater(positionViewAtEnd)
                Component.onCompleted: positionViewAtEnd()

                delegate: Item {
                    id: msg
                    required property string text
                    required property bool fromOperator
                    required property int station
                    required property string stationName
                    required property bool toAll
                    required property var ackedBy
                    required property var waitingFor
                    required property var createdAt
                    width: ListView.view.width - 14
                    height: bubble.height

                    TextMetrics {
                        id: natural
                        font.pixelSize: 15
                        text: msg.text
                    }

                    Rectangle {
                        id: bubble
                        anchors.right: msg.fromOperator ? undefined : parent.right
                        anchors.left: msg.fromOperator ? parent.left : undefined
                        width: Math.min(msg.width * 0.75, Math.max(natural.advanceWidth + 4, meta.implicitWidth, acks.implicitWidth) + 24)
                        height: column.implicitHeight + 16
                        radius: Theme.radius
                        color: msg.fromOperator ? Theme.surfaceAlt : Theme.selection
                        border.color: msg.fromOperator && msg.station > 0 ? Theme.warn : "transparent"

                        ColumnLayout {
                            id: column
                            anchors.fill: parent
                            anchors.margins: 8
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 3
                            Label {
                                id: meta
                                text: (msg.fromOperator ? qsTr("From %1").arg(msg.stationName)
                                                        : msg.toAll ? qsTr("To everyone")
                                                                    : qsTr("To %1 · %2").arg(msg.station).arg(msg.stationName))
                                      + "  ·  " + page.timeOf(msg.createdAt)
                                color: Theme.textMuted
                                font.pixelSize: 12
                            }
                            Label {
                                id: body
                                text: msg.text
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                color: Theme.text
                                font.pixelSize: 15
                                Layout.fillWidth: true
                            }
                            Label {
                                id: acks
                                visible: !msg.fromOperator
                                text: {
                                    const parts = []
                                    if (msg.ackedBy.length > 0)
                                        parts.push(qsTr("✓ %1").arg(msg.ackedBy.join(", ")))
                                    if (msg.waitingFor.length > 0)
                                        parts.push(qsTr("waiting for %1").arg(msg.waitingFor.join(", ")))
                                    return parts.length > 0 ? parts.join("  ·  ") : qsTr("No operators with comms")
                                }
                                color: msg.waitingFor.length > 0 ? Theme.warn : Theme.ok
                                font.pixelSize: 12
                            }
                        }
                    }
                }
            }
        }

        // ---- Composer ----
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: composer.implicitHeight + 20
            radius: Theme.radius
            color: Theme.surface
            border.color: Theme.border

            ColumnLayout {
                id: composer
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    Button {
                        text: qsTr("Everyone")
                        checkable: true
                        checked: page.targets.length === 0
                        highlighted: checked
                        onClicked: page.targets = []
                    }
                    Repeater {
                        model: page.core.stations
                        delegate: Button {
                            required property int number
                            required property string name
                            required property bool commsEnabled
                            visible: commsEnabled
                            text: number + " · " + name
                            checkable: true
                            checked: page.targets.indexOf(number) >= 0
                            highlighted: checked
                            onClicked: page.toggleTarget(number)
                        }
                    }
                }
                RowLayout {
                    spacing: 10
                    TextField {
                        id: input
                        objectName: "messageField"
                        Layout.fillWidth: true
                        placeholderText: page.targets.length === 0 ? qsTr("Message to everyone (Ctrl+L)")
                                                                   : qsTr("Message to %1").arg(page.targets.join(", "))
                        maximumLength: 200
                        onAccepted: page.send()
                        Accessible.name: qsTr("Message")
                    }
                    Label {
                        text: input.length + "/200"
                        color: Theme.textMuted
                        font.pixelSize: 12
                    }
                    Button {
                        text: qsTr("Send")
                        highlighted: true
                        enabled: input.text.trim().length > 0
                        onClicked: page.send()
                    }
                }
            }
        }
    }

    Dialog {
        id: confirmClear
        anchors.centerIn: parent
        modal: true
        title: qsTr("Clear message history?")
        standardButtons: Dialog.Yes | Dialog.Cancel
        Label {
            text: qsTr("Every remote's message list is cleared too.")
            color: Theme.text
        }
        onAccepted: page.core.clearChat()
    }
}
