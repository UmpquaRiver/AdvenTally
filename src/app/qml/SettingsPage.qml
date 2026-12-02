// SPDX-License-Identifier: GPL-3.0-or-later
//
// Settings: web port, appearance, window behaviour, diagnostics, about.
import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Page {
    id: page

    required property CoreHost core
    required property Desktop desktop
    required property string appVersion
    property string themeMode: "system"
    property bool closeToTray: true

    readonly property string firewallHint: {
        const port = core.webPort > 0 ? core.webPort : core.configuredPort
        switch (Qt.platform.os) {
        case "windows":
            return qsTr("The installer allows AdvenTally through Windows Defender Firewall. If phones cannot connect, allow AdvenTally on private networks: Windows Security → Firewall & network protection → Allow an app through firewall.")
        case "osx":
            return qsTr("macOS asks once whether AdvenTally may use the local network. If phones or the switcher cannot connect, turn AdvenTally on in System Settings → Privacy & Security → Local Network.")
        default:
            return qsTr("If a firewall is active, open the port for phones, e.g. “sudo ufw allow %1/tcp” (Ubuntu) or “sudo firewall-cmd --permanent --add-port=%1/tcp && sudo firewall-cmd --reload” (Fedora).").arg(port)
        }
    }

    background: Rectangle { color: Theme.window }
    padding: Theme.pad

    component Section: Rectangle {
        default property alias content: body.data
        property string title
        Layout.fillWidth: true
        implicitHeight: body.implicitHeight + titleLabel.implicitHeight + 40
        radius: Theme.radius
        color: Theme.surface
        border.color: Theme.border
        Label {
            id: titleLabel
            x: 16
            y: 14
            text: parent.title
            font.pixelSize: 16
            font.weight: Font.DemiBold
            color: Theme.text
        }
        ColumnLayout {
            id: body
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: titleLabel.bottom
            anchors.margins: 16
            anchors.topMargin: 10
            spacing: 10
        }
    }

    ScrollView {
        id: scroller
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroller.availableWidth
            spacing: Theme.gap

            PageHeader {
                Layout.fillWidth: true
                title: qsTr("Settings")
            }

            Section {
                title: qsTr("Web remote")
                RowLayout {
                    spacing: 10
                    Label { text: qsTr("Port"); color: Theme.text }
                    SpinBox {
                        id: portBox
                        from: 1
                        to: 65535
                        editable: true
                        value: page.core.configuredPort
                        textFromValue: (v) => String(v)
                        valueFromText: (t) => parseInt(t)
                        Accessible.name: qsTr("Web remote port")
                    }
                    Button {
                        text: qsTr("Apply")
                        enabled: portBox.value !== page.core.webPort
                        onClicked: page.core.setWebPort(portBox.value)
                    }
                    Label {
                        text: page.core.webPort > 0 ? qsTr("Serving on port %1").arg(page.core.webPort)
                                                    : qsTr("Not serving")
                        color: page.core.webPort > 0 ? Theme.textMuted : Theme.bad
                    }
                }
                Label {
                    text: qsTr("Remotes connected now keep working; new ones use the new port. Ports below 1024 may need administrator rights.")
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Label {
                    text: page.firewallHint
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }

            Section {
                title: qsTr("Appearance")
                RowLayout {
                    spacing: 16
                    Repeater {
                        model: [{ key: "system", label: qsTr("Match system") },
                                { key: "light", label: qsTr("Light") },
                                { key: "dark", label: qsTr("Dark") }]
                        RadioButton {
                            required property var modelData
                            text: modelData.label
                            checked: page.themeMode === modelData.key
                            onClicked: page.themeMode = modelData.key
                        }
                    }
                }
            }

            Section {
                title: qsTr("Window")
                CheckBox {
                    text: qsTr("Keep running in the tray when the window is closed")
                    enabled: page.desktop.trayAvailable
                    checked: page.closeToTray && page.desktop.trayAvailable
                    onClicked: page.closeToTray = checked
                }
                Label {
                    visible: !page.desktop.trayAvailable
                    text: Qt.platform.os === "linux"
                          ? qsTr("No system tray found. On GNOME, install the AppIndicator extension. Without a tray, closing the window quits AdvenTally.")
                          : qsTr("No system tray found. Closing the window quits AdvenTally.")
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Label {
                    text: qsTr("Shortcuts: Ctrl+1 … Ctrl+6 switch screens, Ctrl+L writes a message, Esc clears the Live selection.")
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }

            Section {
                title: qsTr("Diagnostics")
                Label {
                    text: qsTr("If something goes wrong, export a diagnostics file and attach it to a bug report. It contains your configuration, the state of switchers and remotes (including IP addresses), and the recent log.")
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                RowLayout {
                    spacing: 8
                    Button {
                        text: qsTr("Export diagnostics…")
                        onClicked: {
                            saveDialog.selectedFile = saveDialog.currentFolder + "/" + page.core.diagnosticsFileName()
                            saveDialog.open()
                        }
                    }
                    Button {
                        text: qsTr("Open log folder")
                        onClicked: page.desktop.openLogFolder()
                    }
                    Button {
                        text: qsTr("Open data folder")
                        onClicked: page.desktop.openDataFolder()
                    }
                    Button {
                        text: qsTr("Check permissions…")
                        onClicked: permissions.open()
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("Recent log")
                        color: Theme.text
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                    }
                    ToolButton {
                        text: qsTr("Refresh")
                        onClicked: logView.text = page.desktop.recentLog()
                    }
                }
                ScrollView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 200
                    TextArea {
                        id: logView
                        readOnly: true
                        wrapMode: TextEdit.NoWrap
                        font.family: "monospace"
                        font.pixelSize: 11
                        text: page.visible ? page.desktop.recentLog() : ""
                        background: Rectangle { color: Theme.surfaceAlt; radius: 4 }
                    }
                }
            }

            Section {
                title: qsTr("About")
                Label {
                    text: qsTr("AdvenTally %1 · Qt %2").arg(page.appVersion).arg(page.desktop.qtVersion)
                    color: Theme.text
                }
                Label {
                    text: qsTr("Free software under the GNU General Public License, version 3 or later.")
                    color: Theme.textMuted
                }
                Label {
                    text: "<a href=\"https://github.com/UmpquaRiver/AdvenTally\">github.com/UmpquaRiver/AdvenTally</a>"
                    textFormat: Text.RichText
                    onLinkActivated: (link) => Qt.openUrlExternally(link)
                    color: Theme.textMuted
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
    }

    FileDialog {
        id: saveDialog
        fileMode: FileDialog.SaveFile
        title: qsTr("Export diagnostics")
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        nameFilters: [qsTr("JSON files (*.json)")]
        defaultSuffix: "json"
        onAccepted: page.core.exportDiagnostics(selectedFile)
    }

    // Phase 0 spike (c): do OS permissions survive an app update?
    Dialog {
        id: permissions
        title: qsTr("Permission check")
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Close

        PermissionProbe { id: probe }

        GridLayout {
            columns: 2
            columnSpacing: 16
            Label { text: qsTr("Microphone"); color: Theme.text }
            Label { text: probe.microphone; font.bold: true; color: Theme.text }
            Label { text: qsTr("Local network"); color: Theme.text }
            Label { text: probe.localNetwork; font.bold: true; color: Theme.text }
            Button {
                Layout.columnSpan: 2
                Layout.fillWidth: true
                text: qsTr("Check permissions")
                onClicked: probe.run()
            }
        }
    }
}
