// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The disks of the computer.
Item {
    id: side
    required property var app
    required property Link link

    Text {
        x: 18
        y: 36 + Theme.px(16)
        text: qsTr("Disks")
        color: Theme.dim
        font.pixelSize: Theme.px(11)
        font.weight: Font.DemiBold
    }
    ListView {
        id: list
        anchors { fill: parent; topMargin: 42 + Theme.px(30); bottomMargin: 20 + Theme.px(28); leftMargin: 8; rightMargin: 8 }
        clip: true
        spacing: 2
        boundsBehavior: Flickable.StopAtBounds
        model: side.link.devices
        delegate: Rectangle {
            id: item
            required property var modelData
            readonly property bool on: modelData.path === side.app.device?.path
            readonly property int waiting: side.link.operations.filter(o => o.device === modelData.path).length
            width: list.width
            height: Theme.px(66)
            radius: 12
            color: on ? Qt.alpha(Theme.accent, Theme.dark ? 0.24 : 0.16) : area.containsMouse ? Theme.hover : "transparent"
            Accessible.role: Accessible.ListItem
            Accessible.name: modelData.model + " " + modelData.path + " " + Disks.size(modelData.size)
            Accessible.selected: on
            Accessible.onPressAction: side.app.choose(modelData.path)

            Glyph {
                x: 10
                y: Theme.px(11)
                size: Theme.px(20)
                name: Disks.glyphs[item.modelData.kind]
                color: item.on ? Theme.accent : Theme.dim
            }
            Text {
                x: 18 + Theme.px(20)
                y: Theme.px(9)
                width: parent.width - x - 10 - (badge.visible ? badge.width + 4 : 0)
                elide: Text.ElideRight
                text: item.modelData.model || Disks.short(item.modelData.path)
                textFormat: Text.PlainText
                color: Theme.text
                font.pixelSize: Theme.px(13)
                font.weight: Font.Medium
            }
            Text {
                x: 18 + Theme.px(20)
                y: Theme.px(27)
                width: parent.width - x - 10
                elide: Text.ElideRight
                text: Disks.short(item.modelData.path) + " · " + Disks.size(item.modelData.size)
                textFormat: Text.PlainText
                color: Theme.dim
                font.pixelSize: Theme.px(11)
            }
            Rectangle {
                id: badge
                visible: item.waiting > 0
                anchors { right: parent.right; rightMargin: 9 }
                y: Theme.px(9)
                width: Math.max(Theme.px(17), count.implicitWidth + 9)
                height: Theme.px(17)
                radius: height / 2
                color: Theme.accent
                Text { id: count; anchors.centerIn: parent; text: item.waiting; color: Theme.accentText; font.pixelSize: Theme.px(10); font.weight: Font.Bold }
            }
            Row { // a small map
                x: 18 + Theme.px(20)
                y: Theme.px(49)
                spacing: 1.5
                Repeater {
                    model: item.modelData.partitions
                    Rectangle {
                        required property var modelData
                        width: Math.max(3, (item.width - 28 - Theme.px(20)) * modelData.size / item.modelData.size - 1.5)
                        height: 5
                        radius: 2.5
                        color: Disks.empty(modelData) ? Theme.line : Disks.color(modelData.fs)
                    }
                }
            }
            MouseArea {
                id: area
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: mouse => {
                    side.app.choose(item.modelData.path);
                    if (mouse.button === Qt.RightButton)
                        side.app.diskMenu(item.mapToItem(null, mouse.x, mouse.y));
                }
            }
        }
    }
    Row {
        anchors { left: parent.left; bottom: parent.bottom; margins: 10 }
        spacing: 2
        GlyphButton {
            glyph: "database"
            label: qsTr("What each file system can do")
            enabled: side.link.systems.length > 0
            onClicked: side.app.showSupport()
        }
        GlyphButton { glyph: "info"; label: qsTr("About"); onClicked: side.app.showAbout() }
    }
}
