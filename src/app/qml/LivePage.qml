// SPDX-License-Identifier: GPL-3.0-or-later
//
// Live: the screen to keep open during a show. Switcher status, every
// station's tally, and the chat with operators. Click stations to choose who
// the next message, or talk, goes to; with none chosen it goes to everyone.
//
// Talk: hold the button (or the talk key) to talk; a quick click or tap
// keeps talking until the next click.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Page {
    id: page

    required property CoreHost core
    property bool active

    /** Asks the window to show another screen (e.g. "sources"). */
    signal openPage(string key)

    /** Station numbers the next message goes to; empty means everyone. */
    property var selected: []
    /** The push-to-talk key (Desktop.pttKey); null in tests. */
    property var pttKey: null

    // ---- Talk: hold to talk, a quick tap keeps it on ----
    property bool talkLatched: false
    property double talkPressedAt: 0
    property bool talkIgnoreRelease: false
    function talkDown() {
        if (talkLatched) {
            talkLatched = false
            talkIgnoreRelease = true
            core.setTalking(false, [])
            return
        }
        talkPressedAt = Date.now()
        core.setTalking(true, selected)
    }
    function talkUp() {
        if (talkIgnoreRelease) {
            talkIgnoreRelease = false
            return
        }
        if (!core.talking)
            return
        if (Date.now() - talkPressedAt < 300)
            talkLatched = true
        else
            core.setTalking(false, [])
    }
    onSelectedChanged: if (core.talking) core.setTalking(true, selected)
    Connections {
        target: page.pttKey
        function onPressed() { page.talkDown() }
        function onReleased() { page.talkUp() }
    }
    /** Targeted stations that have no remote with audio on. */
    readonly property string noListener: {
        page.core.remoteCount // re-evaluate on every update
        const missing = []
        let anyAudio = false
        for (let i = 0; i < core.stations.count; ++i) {
            const s = core.stations.at(i)
            if (s.audioDevices > 0)
                anyAudio = true
            if (selected.indexOf(s.number) >= 0 && s.audioDevices === 0)
                missing.push(s.number + " · " + s.name)
        }
        if (selected.length === 0)
            return anyAudio ? "" : qsTr("No remote has audio on")
        return missing.length > 0 ? qsTr("No audio on: %1").arg(missing.join(", ")) : ""
    }

    function isSelected(n) { return selected.indexOf(n) >= 0 }
    function toggle(n) {
        const s = selected.slice()
        const i = s.indexOf(n)
        if (i >= 0) s.splice(i, 1)
        else s.push(n)
        s.sort((a, b) => a - b)
        selected = s
    }
    function selectAll() {
        const s = []
        for (let i = 0; i < core.stations.count; ++i)
            if (core.stations.at(i).commsEnabled)
                s.push(core.stations.at(i).number)
        selected = s
    }
    function stationName(n) {
        for (let i = 0; i < core.stations.count; ++i)
            if (core.stations.at(i).number === n)
                return core.stations.at(i).name
        return ""
    }
    function recipientText() {
        if (selected.length === 0)
            return qsTr("Everyone")
        if (selected.length === 1)
            return selected[0] + " · " + stationName(selected[0])
        return qsTr("%1 stations").arg(selected.length)
    }
    function send() {
        const text = messageField.text.trim()
        if (text.length === 0)
            return
        core.sendChat(selected, text)
        messageField.clear()
    }
    function timeOf(d) { return Qt.formatTime(d, "hh:mm") }

    background: Rectangle { color: Theme.window }
    padding: Theme.pad

    Shortcut {
        enabled: page.active
        sequence: "Ctrl+L"
        onActivated: messageField.forceActiveFocus()
    }
    Shortcut {
        enabled: page.active && page.selected.length > 0
        sequence: "Esc"
        onActivated: page.selected = []
    }

    RowLayout {
        anchors.fill: parent
        spacing: Theme.pad

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.gap

            // ---- Switchers ----
            Panel {
                Layout.fillWidth: true
                title: qsTr("Switchers")
                contentHeight: switcherFlow.implicitHeight

                Flow {
                    id: switcherFlow
                    width: parent.width
                    spacing: 18

                    Repeater {
                        model: page.core.sources
                        delegate: RowLayout {
                            required property string name
                            required property string status
                            required property string detail
                            required property bool isEnabled
                            spacing: 6
                            opacity: isEnabled ? 1 : 0.5
                            StatusDot { dotColor: Theme.statusColor(parent.status) }
                            Label {
                                text: parent.name
                                font.weight: Font.Bold
                                color: Theme.text
                            }
                            Label {
                                text: parent.detail.length > 0 && parent.status !== "connected"
                                      ? parent.detail : Theme.statusLabel(parent.status)
                                color: parent.status === "failed" ? Theme.bad : Theme.textMuted
                                elide: Text.ElideRight
                                Layout.maximumWidth: 260
                            }
                        }
                    }
                    RowLayout {
                        visible: page.core.sources.count === 0
                        spacing: 8
                        Label {
                            text: qsTr("No switchers yet.")
                            color: Theme.textMuted
                        }
                        Button {
                            text: qsTr("Add a switcher…")
                            onClicked: page.openPage("sources")
                        }
                    }
                }
            }

            // ---- Stations ----
            Panel {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: qsTr("Stations")

                actions: [
                    Rectangle {
                        visible: page.core.transition
                        radius: 3
                        color: Theme.program
                        implicitWidth: transitionLabel.implicitWidth + 12
                        implicitHeight: transitionLabel.implicitHeight + 4
                        Label {
                            id: transitionLabel
                            anchors.centerIn: parent
                            text: qsTr("TRANSITION")
                            color: "#ffffff"
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.Bold
                        }
                    }
                ]

                Label {
                    anchors.centerIn: parent
                    visible: page.core.stations.count === 0
                    width: parent.width - 40
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("No stations yet. They appear when a switcher connects.")
                    color: Theme.textMuted
                }

                GridView {
                    id: grid
                    objectName: "stationGrid"
                    anchors.fill: parent
                    clip: true
                    readonly property int columns: Math.max(1, Math.floor(width / 165))
                    cellWidth: Math.floor(width / columns)
                    cellHeight: 100
                    model: page.core.stations
                    keyNavigationEnabled: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}

                    delegate: Item {
                        id: cell
                        required property int number
                        required property string name
                        required property string tally
                        required property bool showOnTally
                        required property bool commsEnabled
                        required property int devices
                        required property int audioDevices
                        required property int unacked
                        width: grid.cellWidth
                        height: grid.cellHeight

                        StationTile {
                            anchors.fill: parent
                            anchors.margins: 5
                            number: cell.number
                            name: cell.name
                            tally: cell.tally
                            showOnTally: cell.showOnTally
                            commsEnabled: cell.commsEnabled
                            devices: cell.devices
                            audioDevices: cell.audioDevices
                            unacked: cell.unacked
                            selected: page.isSelected(cell.number)
                            onSelectToggled: page.toggle(cell.number)
                        }
                    }
                }
            }
        }

        // ---- Chat ----
        Panel {
            Layout.preferredWidth: Math.max(320, Math.min(440, page.availableWidth * 0.36))
            Layout.fillHeight: true
            title: qsTr("Chat")

            actions: [
                ToolButton {
                    text: qsTr("Clear…")
                    visible: page.core.chat.count > 0
                    onClicked: confirmClear.open()
                }
            ]

            ColumnLayout {
                anchors.fill: parent
                spacing: 8

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Label {
                        anchors.centerIn: parent
                        visible: page.core.chat.count === 0
                        text: qsTr("No messages")
                        color: Theme.textMuted
                    }

                    ListView {
                        id: history
                        anchors.fill: parent
                        clip: true
                        spacing: 8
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
                            readonly property bool pending: !fromOperator && waitingFor.length > 0
                            width: ListView.view.width - 12
                            height: bubble.height

                            TextMetrics {
                                id: natural
                                font: body.font
                                text: msg.text
                            }

                            Rectangle {
                                id: bubble
                                anchors.right: msg.fromOperator ? undefined : parent.right
                                anchors.left: msg.fromOperator ? parent.left : undefined
                                width: Math.min(msg.width * 0.85,
                                                Math.max(natural.advanceWidth + 4, meta.implicitWidth) + 20)
                                height: column.implicitHeight + 12
                                radius: Theme.radius
                                color: msg.fromOperator ? Theme.surface : Theme.selection
                                border.color: msg.fromOperator ? Theme.border : "transparent"

                                ColumnLayout {
                                    id: column
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    spacing: 2
                                    RowLayout {
                                        id: meta
                                        spacing: 6
                                        Label {
                                            text: msg.fromOperator ? msg.stationName
                                                : msg.toAll ? qsTr("Everyone") : msg.station + " · " + msg.stationName
                                            color: Theme.textMuted
                                            font.pixelSize: Theme.fontSmall
                                            font.weight: msg.fromOperator ? Font.Bold : Font.Normal
                                        }
                                        Label {
                                            text: page.timeOf(msg.createdAt)
                                            color: Theme.textMuted
                                            font.pixelSize: Theme.fontSmall
                                        }
                                        // Acknowledged by everyone, or still waiting.
                                        Label {
                                            visible: !msg.fromOperator
                                            text: msg.pending ? "○" : "✓"
                                            color: msg.pending ? Theme.textMuted : Theme.ok
                                            font.pixelSize: Theme.fontSmall
                                            font.weight: Font.Bold
                                            HoverHandler { id: ackHover }
                                            ToolTip.visible: ackHover.hovered
                                            ToolTip.text: {
                                                const parts = []
                                                if (msg.ackedBy.length > 0)
                                                    parts.push(qsTr("Seen by %1").arg(msg.ackedBy.join(", ")))
                                                if (msg.waitingFor.length > 0)
                                                    parts.push(qsTr("Waiting for %1").arg(msg.waitingFor.join(", ")))
                                                return parts.length > 0 ? parts.join("\n") : qsTr("No stations with messages")
                                            }
                                        }
                                    }
                                    Label {
                                        id: body
                                        text: msg.text
                                        textFormat: Text.PlainText
                                        wrapMode: Text.Wrap
                                        color: Theme.text
                                        Layout.fillWidth: true
                                    }
                                }
                            }
                        }
                    }
                }

                // ---- Talk ----
                AbstractButton {
                    id: talkButton
                    objectName: "talkButton"
                    Layout.fillWidth: true
                    implicitHeight: 34
                    leftPadding: 12
                    rightPadding: 12
                    focusPolicy: Qt.NoFocus
                    onPressed: page.talkDown()
                    onReleased: page.talkUp()
                    onCanceled: page.talkUp()
                    Accessible.name: qsTr("Talk to %1").arg(page.recipientText())

                    background: Rectangle {
                        radius: Theme.radius
                        color: page.core.talking ? Theme.accent : talkButton.hovered ? Theme.surfaceAlt : Theme.surface
                        border.color: page.core.talking ? Theme.focus : Theme.controlEdge
                        // Microphone level.
                        Rectangle {
                            visible: page.core.talking
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.margins: 1
                            width: (parent.width - 2) * Math.min(1, page.core.talkLevel * 1.5)
                            radius: Theme.radius
                            color: Qt.rgba(1, 1, 1, 0.2)
                        }
                    }
                    contentItem: RowLayout {
                        spacing: 8
                        Label {
                            text: !page.core.talking ? qsTr("Hold to talk")
                                : page.talkLatched ? qsTr("Talking to %1 · click to stop").arg(page.recipientText())
                                : qsTr("Talking to %1").arg(page.recipientText())
                            color: page.core.talking ? "#ffffff" : Theme.text
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Label {
                            visible: !page.core.talking && text.length > 0
                            text: page.pttKey ? page.pttKey.keyName : ""
                            color: Theme.textMuted
                            font.pixelSize: Theme.fontSmall
                        }
                    }
                }
                Label {
                    objectName: "noListener"
                    visible: page.core.talking && page.noListener.length > 0
                    text: page.noListener
                    color: Theme.warn
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Button {
                        id: recipientButton
                        objectName: "recipientButton"
                        text: page.recipientText() + "  ▾"
                        Layout.maximumWidth: 150
                        onClicked: recipientMenu.popup(recipientButton, 0, -recipientMenu.implicitHeight)
                        Accessible.name: qsTr("Send to %1").arg(page.recipientText())

                        Menu {
                            id: recipientMenu
                            MenuItem {
                                text: qsTr("Everyone")
                                checkable: true
                                checked: page.selected.length === 0
                                onTriggered: {
                                    page.selected = []
                                    checked = Qt.binding(() => page.selected.length === 0)
                                }
                            }
                            MenuSeparator {}
                            Instantiator {
                                model: page.core.stations
                                delegate: MenuItem {
                                    required property int number
                                    required property string name
                                    required property bool commsEnabled
                                    text: number + " · " + name
                                    enabled: commsEnabled
                                    checkable: true
                                    checked: page.isSelected(number)
                                    onTriggered: {
                                        page.toggle(number)
                                        checked = Qt.binding(() => page.isSelected(number))
                                    }
                                }
                                onObjectAdded: (index, object) => recipientMenu.insertItem(index + 2, object)
                                onObjectRemoved: (index, object) => recipientMenu.removeItem(object)
                            }
                        }
                    }
                    TextField {
                        id: messageField
                        objectName: "messageField"
                        Layout.fillWidth: true
                        placeholderText: qsTr("Message")
                        maximumLength: 200
                        onAccepted: page.send()
                        Accessible.name: qsTr("Message")
                    }
                    Button {
                        text: qsTr("Send")
                        enabled: messageField.text.trim().length > 0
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
        title: qsTr("Clear the chat?")
        standardButtons: Dialog.Yes | Dialog.Cancel
        Label {
            text: qsTr("Every remote's message list is cleared too.")
            color: Theme.text
        }
        onAccepted: page.core.clearChat()
    }
}
