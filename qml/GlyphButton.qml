// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

Item {
    id: button
    property string glyph
    property string label // what it does, for screen readers
    property bool active: false
    property bool spinning: false
    signal clicked
    opacity: enabled ? 1 : 0.35
    implicitWidth: Theme.px(28)
    implicitHeight: Theme.px(28)
    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.onPressAction: clicked()

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: button.active ? Qt.alpha(Theme.accent, 0.22) : area.containsMouse ? Theme.hover : "transparent"
    }
    Glyph {
        anchors.centerIn: parent
        name: button.glyph
        size: Theme.px(17)
        color: button.active ? Theme.accent : area.containsMouse ? Theme.text : Theme.dim
        RotationAnimation on rotation {
            running: button.spinning && Theme.pace > 0
            loops: Animation.Infinite
            from: 0
            to: 360
            duration: 1100
            onStopped: button.children[1].rotation = 0
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        onClicked: button.clicked()
    }
    Tip { shown: area.containsMouse; text: button.label }
}
