// SPDX-License-Identifier: GPL-3.0-or-later
//
// A radio button drawn from the theme, so it reads clearly in light and dark.
import QtQuick
import QtQuick.Controls

RadioButton {
    id: control
    spacing: 6

    indicator: Rectangle {
        implicitWidth: 16
        implicitHeight: 16
        x: control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        radius: width / 2
        color: Theme.surface
        border.color: control.checked || control.visualFocus ? Theme.accent : Theme.textMuted
        border.width: control.visualFocus ? 2 : 1
        opacity: control.enabled ? 1 : 0.4
        Rectangle {
            anchors.centerIn: parent
            width: 8
            height: 8
            radius: 4
            color: Theme.accent
            visible: control.checked
        }
    }
    contentItem: Label {
        leftPadding: control.indicator.width + control.spacing
        verticalAlignment: Text.AlignVCenter
        text: control.text
        color: Theme.text
        opacity: control.enabled ? 1 : 0.5
    }
}
