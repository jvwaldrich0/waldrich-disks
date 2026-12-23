// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// What is chosen in a list, which opens over the sheet.
Rectangle {
    id: box
    property string label
    property var items: [] // of Picker
    property int current: -1
    property Picker picker
    signal picked(int index)
    implicitWidth: 200
    implicitHeight: 40
    radius: 12
    opacity: enabled ? 1 : 0.45
    color: area.containsMouse ? Qt.tint(Theme.field, Theme.hover) : Theme.field
    border.color: activeFocus ? Theme.accent : Theme.line
    activeFocusOnTab: true
    Accessible.role: Accessible.ComboBox
    Accessible.name: label + " " + value.text
    Accessible.onPressAction: show()
    Keys.onSpacePressed: show()
    Keys.onReturnPressed: show()

    function show() {
        picker.show(items, current, i => box.picked(i));
    }

    Text {
        id: name
        anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
        text: box.label
        color: Theme.dim
        font.pixelSize: 12
    }
    Row {
        anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
        spacing: 7
        Rectangle {
            visible: !!box.items[box.current]?.color
            anchors.verticalCenter: parent.verticalCenter
            width: 10
            height: 10
            radius: 4
            color: box.items[box.current]?.color ?? "transparent"
        }
        Text {
            id: value
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, box.width - name.width - 70)
            elide: Text.ElideRight
            text: box.items[box.current]?.name ?? ""
            textFormat: Text.PlainText
            color: Theme.text
            font.pixelSize: 14
        }
        Glyph {
            anchors.verticalCenter: parent.verticalCenter
            name: "keyboard-arrow-down"
            size: 16
            color: Theme.dim
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        onClicked: box.show()
    }
}
