// SPDX-License-Identifier: GPL-3.0-or-later
//
// A selectable row in a list panel: tinted when selected, with a bar on its
// left edge. Supply the contentItem.
import QtQuick
import QtQuick.Controls

AbstractButton {
    id: row

    property bool selected

    width: ListView.view ? ListView.view.width : implicitWidth
    implicitHeight: 48
    leftPadding: 14
    rightPadding: 10
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.ListItem
    Accessible.selected: selected

    background: Rectangle {
        color: row.selected ? Theme.selection
             : row.hovered ? Qt.rgba(Theme.text.r, Theme.text.g, Theme.text.b, 0.05) : "transparent"
        border.width: row.visualFocus ? 1 : 0
        border.color: Theme.focus
        Rectangle {
            visible: row.selected
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 3
            color: Theme.focus
        }
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.border
        }
    }
}
