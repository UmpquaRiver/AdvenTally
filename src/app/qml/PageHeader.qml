// SPDX-License-Identifier: GPL-3.0-or-later
//
// Title row of a screen, with room for actions on the right.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: header
    property string title
    property string subtitle
    default property alias actions: actionRow.data

    spacing: Theme.gap
    ColumnLayout {
        spacing: 2
        Layout.fillWidth: true
        Label {
            text: header.title
            font.pixelSize: 22
            font.weight: Font.DemiBold
            color: Theme.text
            Accessible.role: Accessible.Heading
        }
        Label {
            visible: text.length > 0
            text: header.subtitle
            color: Theme.textMuted
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
    }
    RowLayout {
        id: actionRow
        spacing: 8
    }
}
