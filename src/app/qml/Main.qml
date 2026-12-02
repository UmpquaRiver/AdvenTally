// SPDX-License-Identifier: GPL-3.0-or-later
//
// The admin window: a sidebar with the six screens, status at a glance, and
// desktop behaviour (tray, remembered window state, keyboard shortcuts).
import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root

    required property string appVersion
    required property CoreHost core
    required property Desktop desktop
    required property string initialPage
    required property string themeOverride
    required property bool smokeTest

    readonly property var pages: [
        { key: "live", title: qsTr("Live") },
        { key: "comms", title: qsTr("Comms") },
        { key: "sources", title: qsTr("Switchers") },
        { key: "stations", title: qsTr("Stations") },
        { key: "devices", title: qsTr("Devices") },
        { key: "settings", title: qsTr("Settings") }
    ]
    property int currentPage: 0

    function showPage(key) {
        for (let i = 0; i < pages.length; ++i)
            if (pages[i].key === key)
                currentPage = i
    }
    function bringToFront() {
        if (visibility === Window.Minimized || !visible)
            showNormal()
        raise()
        requestActivate()
    }
    function saveWindowState() {
        windowState.maximized = visibility === Window.Maximized
        if (visibility === Window.Windowed) {
            windowState.x = x
            windowState.y = y
            windowState.width = width
            windowState.height = height
        }
        windowState.page = pages[currentPage].key
    }

    width: 1180
    height: 760
    minimumWidth: 900
    minimumHeight: 600
    title: qsTr("AdvenTally")
    color: Theme.window

    // Fusion draws every control from the palette, so this is the whole theme.
    palette {
        window: Theme.window
        windowText: Theme.text
        base: Theme.surface
        alternateBase: Theme.surfaceAlt
        text: Theme.text
        button: Theme.surfaceAlt
        buttonText: Theme.text
        brightText: "#ffffff"
        highlight: Theme.accent
        highlightedText: Theme.accentText
        placeholderText: Theme.textMuted
        toolTipBase: Theme.surface
        toolTipText: Theme.text
        light: Theme.dark ? "#3a404b" : "#ffffff"
        midlight: Theme.dark ? "#323843" : "#eceef2"
        mid: Theme.border
        dark: Theme.dark ? "#101216" : "#a9afb9"
        shadow: "#000000"
        link: Theme.accent
    }

    Settings {
        id: windowState
        category: "window"
        property int x: -1
        property int y: -1
        property int width: 1180
        property int height: 760
        property bool maximized: false
        property string page: "live"
    }
    Settings {
        id: prefs
        category: "preferences"
        property string theme: "system"
        property bool closeToTray: true
        property bool trayHintShown: false
    }

    Binding {
        target: Theme
        property: "mode"
        value: root.themeOverride.length > 0 ? root.themeOverride : prefs.theme
    }
    Binding {
        target: root.desktop
        property: "trayToolTip"
        value: qsTr("AdvenTally: %1 of %2 switchers connected, %3 remotes")
               .arg(root.core.connectedSources).arg(root.core.sources.count).arg(root.core.clients.count)
    }

    Component.onCompleted: {
        // Restore the last size and position, if it is still on a screen.
        width = Math.max(minimumWidth, windowState.width)
        height = Math.max(minimumHeight, windowState.height)
        if (windowState.x >= 0 && windowState.y >= 0) {
            for (let i = 0; i < Qt.application.screens.length; ++i) {
                const s = Qt.application.screens[i]
                if (windowState.x >= s.virtualX && windowState.x < s.virtualX + s.width - 100
                        && windowState.y >= s.virtualY && windowState.y < s.virtualY + s.height - 100) {
                    x = windowState.x
                    y = windowState.y
                    break
                }
            }
        }
        showPage(initialPage.length > 0 ? initialPage : windowState.page)
        if (windowState.maximized && !smokeTest)
            showMaximized()
        else
            show()
    }

    onClosing: function (close) {
        if (smokeTest)
            return // tests and --smoke-test: just close
        saveWindowState()
        if (desktop.trayAvailable && prefs.closeToTray) {
            // Keep serving tally; the tray icon brings the window back.
            close.accepted = false
            hide()
            if (!prefs.trayHintShown) {
                desktop.notify(qsTr("AdvenTally is still running"),
                               qsTr("Tally keeps working. Use the tray icon to open the window or quit."))
                prefs.trayHintShown = true
            }
            return
        }
        Qt.quit()
    }

    Connections {
        target: root.desktop
        function onActivateRequested() { root.bringToFront() }
        function onQuitRequested() { root.saveWindowState() }
    }
    // macOS: clicking the Dock icon while the window is closed brings it back.
    Connections {
        target: Qt.application
        enabled: Qt.platform.os === "osx"
        function onStateChanged() {
            if (Qt.application.state === Qt.ApplicationActive && !root.visible && !root.smokeTest)
                root.bringToFront()
        }
    }

    // ---- Keyboard ----
    Repeater {
        model: root.pages.length
        Item {
            required property int index
            Shortcut {
                sequence: "Ctrl+" + (index + 1)
                context: Qt.ApplicationShortcut
                onActivated: root.currentPage = index
            }
        }
    }
    Shortcut {
        sequence: StandardKey.Preferences
        context: Qt.ApplicationShortcut
        onActivated: root.showPage("settings")
    }
    Shortcut {
        sequence: StandardKey.Quit
        context: Qt.ApplicationShortcut
        onActivated: { root.saveWindowState(); Qt.quit() }
    }

    // ---- Notices ----
    Connections {
        target: root.core
        function onNotice(message) { toast.show(message) }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ---- Sidebar ----
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 210
            color: Theme.sidebar

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 4

                RowLayout {
                    Layout.bottomMargin: 14
                    Layout.leftMargin: 6
                    spacing: 10
                    Image {
                        source: "qrc:/icons/adventally.png"
                        sourceSize: Qt.size(28, 28)
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                    }
                    Label {
                        text: qsTr("AdvenTally")
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                        color: Theme.text
                    }
                }

                Repeater {
                    model: root.pages
                    delegate: ItemDelegate {
                        id: nav
                        required property var modelData
                        required property int index
                        readonly property bool current: root.currentPage === index
                        readonly property int badge: modelData.key === "comms" ? root.core.unackedTotal
                                                   : modelData.key === "devices" ? root.core.clients.count : 0
                        Layout.fillWidth: true
                        implicitHeight: 38
                        focusPolicy: Qt.TabFocus
                        onClicked: root.currentPage = index
                        Accessible.name: modelData.title
                        background: Rectangle {
                            radius: 6
                            color: nav.current ? Theme.selection
                                 : nav.hovered ? Qt.rgba(Theme.text.r, Theme.text.g, Theme.text.b, 0.06) : "transparent"
                            border.width: nav.visualFocus ? 2 : 0
                            border.color: Theme.accent
                        }
                        contentItem: RowLayout {
                            spacing: 8
                            Label {
                                text: nav.modelData.title
                                color: Theme.text
                                font.weight: nav.current ? Font.DemiBold : Font.Normal
                                Layout.fillWidth: true
                            }
                            Rectangle {
                                visible: nav.badge > 0
                                radius: height / 2
                                color: nav.modelData.key === "comms" ? Theme.bad : Theme.surfaceAlt
                                implicitHeight: 20
                                implicitWidth: Math.max(20, badgeText.implicitWidth + 12)
                                Label {
                                    id: badgeText
                                    anchors.centerIn: parent
                                    text: nav.badge
                                    font.pixelSize: 12
                                    color: nav.modelData.key === "comms" ? "#ffffff" : Theme.text
                                }
                            }
                            Label {
                                text: "Ctrl+" + (nav.index + 1)
                                visible: nav.hovered
                                color: Theme.textMuted
                                font.pixelSize: 11
                            }
                        }
                    }
                }

                Item { Layout.fillHeight: true }

                // ---- Status at a glance ----
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 6
                    spacing: 6
                    RowLayout {
                        spacing: 8
                        StatusDot {
                            dotColor: root.core.sources.count === 0 ? Theme.idle
                                    : root.core.connectedSources === root.core.sources.count ? Theme.ok
                                    : root.core.connectedSources > 0 ? Theme.warn : Theme.bad
                        }
                        Label {
                            text: qsTr("%1 of %2 switchers").arg(root.core.connectedSources).arg(root.core.sources.count)
                            color: Theme.textMuted
                        }
                    }
                    RowLayout {
                        spacing: 8
                        StatusDot { dotColor: root.core.clients.count > 0 ? Theme.ok : Theme.idle }
                        Label {
                            text: qsTr("%n remote(s)", "", root.core.clients.count)
                            color: Theme.textMuted
                        }
                    }
                    Label {
                        text: root.core.webPort > 0 ? qsTr("Port %1").arg(root.core.webPort) : qsTr("Web port closed")
                        color: root.core.webPort > 0 ? Theme.textMuted : Theme.bad
                    }
                    Label {
                        text: qsTr("v%1").arg(root.appVersion)
                        color: Theme.textMuted
                        opacity: 0.7
                        font.pixelSize: 11
                    }
                }
            }
        }

        // ---- Content ----
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Repeater {
                model: [
                    { text: root.core.startError, error: true },
                    { text: root.core.warning, error: false }
                ]
                delegate: Rectangle {
                    required property var modelData
                    visible: modelData.text.length > 0
                    Layout.fillWidth: true
                    implicitHeight: bannerText.implicitHeight + 16
                    color: modelData.error ? Theme.bad : Theme.warn
                    Label {
                        id: bannerText
                        anchors.fill: parent
                        anchors.margins: 8
                        anchors.leftMargin: Theme.pad
                        text: parent.modelData.text
                        color: "#ffffff"
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                    }
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: root.currentPage

                LivePage { core: root.core; active: root.currentPage === 0 }
                CommsPage { core: root.core; active: root.currentPage === 1 }
                SourcesPage { core: root.core }
                StationsPage { core: root.core }
                DevicesPage { core: root.core; desktop: root.desktop }
                SettingsPage {
                    core: root.core
                    desktop: root.desktop
                    appVersion: root.appVersion
                    themeMode: prefs.theme
                    closeToTray: prefs.closeToTray
                    onThemeModeChanged: prefs.theme = themeMode
                    onCloseToTrayChanged: prefs.closeToTray = closeToTray
                }
            }
        }
    }

    // ---- Toast ----
    Popup {
        id: toast
        property string message
        function show(text) {
            message = text
            open()
            toastTimer.restart()
        }
        x: (root.width - width) / 2 + 105
        y: root.height - height - 24
        padding: 12
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            radius: Theme.radius
            color: Theme.dark ? "#eef0f3" : "#23262d"
        }
        contentItem: Label {
            text: toast.message
            color: Theme.dark ? "#1a1d23" : "#ffffff"
            wrapMode: Text.WordWrap
            width: Math.min(implicitWidth, root.width * 0.6)
        }
        Timer {
            id: toastTimer
            interval: 5000
            onTriggered: toast.close()
        }
    }
}
