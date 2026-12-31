// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The partitions one below the other, with what the bar has no room for.
Item {
    id: table
    required property var app
    readonly property var parts: Disks.flat(app.device)
    readonly property bool wide: width > Theme.px(560)
    readonly property bool flags: width > Theme.px(660)
    // where each column starts
    readonly property real atSystem: wide ? width * 0.29 : width * 0.36
    readonly property real atMount: wide ? width * 0.45 : -1
    readonly property real atSize: flags ? width * 0.62 : wide ? width * 0.68 : width * 0.58
    readonly property real atFlags: flags ? width * 0.87 : -1

    component Head: Text {
        color: Theme.faint
        font.pixelSize: Theme.px(11)
        font.weight: Font.Medium
    }
    Head { x: 22 + Theme.px(12); text: qsTr("Partition") }
    Head { x: table.atSystem; width: (table.wide ? table.atMount : table.atSize) - x - 6; elide: Text.ElideRight; text: qsTr("System") }
    Head { visible: table.wide; x: table.atMount; text: qsTr("Mounted on") }
    Head { x: table.atSize; text: qsTr("Size and use") }
    Head { visible: table.flags; x: table.atFlags; text: qsTr("Flags") }

    ListView {
        id: list
        anchors { fill: parent; topMargin: 6 + Theme.px(14) }
        clip: true
        spacing: 2
        boundsBehavior: Flickable.StopAtBounds
        bottomMargin: 6
        model: table.parts
        Connections {
            target: table.app
            function onPartitionChanged() {
                const at = table.parts.findIndex(p => table.app.partition && Disks.same(p.index, table.app.partition.index));
                if (at >= 0)
                    list.positionViewAtIndex(at, ListView.Contain);
            }
        }
        delegate: Rectangle {
            id: item
            required property var modelData
            readonly property var part: modelData
            readonly property bool empty: Disks.empty(part)
            readonly property bool measured: part.used >= 0 && !empty && part.type !== "extended" && !(part.encrypted && !part.open)
            readonly property bool on: table.app.partition !== null && Disks.same(table.app.partition.index, part.index)
            readonly property int indent: part.index.length > 1 ? 16 : 0
            width: list.width
            height: Theme.px(46)
            radius: 12
            color: on ? Qt.alpha(Theme.accent, Theme.dark ? 0.24 : 0.16) : area.containsMouse ? Theme.hover : Theme.row
            Accessible.role: Accessible.ListItem
            Accessible.name: Disks.title(part) + " " + part.fsText + " " + part.label + " " + Disks.size(part.size)
            Accessible.selected: on
            Accessible.onPressAction: table.app.pick(part)

            Rectangle {
                x: 12 + item.indent
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.px(12)
                height: width
                radius: 4.5
                color: item.empty ? "transparent" : Disks.color(item.part.fs)
                border.width: item.empty ? 1.2 : 0
                border.color: Theme.faint
            }
            Column {
                x: 22 + Theme.px(12) + item.indent
                anchors.verticalCenter: parent.verticalCenter
                width: table.atSystem - x - 10
                Row {
                    width: parent.width
                    spacing: 5
                    Text {
                        width: Math.min(implicitWidth, parent.width - (item.part.encrypted ? 5 + Theme.px(14) : 0) - (item.part.messages.length ? 5 + Theme.px(14) : 0))
                        elide: Text.ElideMiddle
                        text: Disks.title(item.part)
                        textFormat: Text.PlainText
                        color: item.empty ? Theme.dim : Theme.text
                        font.pixelSize: Theme.px(13)
                        font.weight: Font.Medium
                    }
                    Glyph { visible: item.part.encrypted; anchors.verticalCenter: parent.verticalCenter; size: Theme.px(13); name: item.part.open ? "lock-open" : "lock"; color: Theme.dim }
                    Glyph { visible: item.part.messages.length > 0; anchors.verticalCenter: parent.verticalCenter; size: Theme.px(14); name: "warning"; color: Theme.warning }
                }
                Text {
                    visible: text !== ""
                    width: parent.width
                    elide: Text.ElideRight
                    text: item.part.name
                    textFormat: Text.PlainText
                    color: Theme.dim
                    font.pixelSize: Theme.px(11)
                }
            }
            Column {
                x: table.atSystem
                anchors.verticalCenter: parent.verticalCenter
                width: (table.wide ? table.atMount : table.atSize) - x - 10
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: item.empty ? "" : item.part.fsText
                    textFormat: Text.PlainText
                    color: Theme.text
                    font.pixelSize: Theme.px(13)
                }
                Text {
                    visible: text !== ""
                    width: parent.width
                    elide: Text.ElideRight
                    text: item.part.label
                    textFormat: Text.PlainText
                    color: Theme.dim
                    font.pixelSize: Theme.px(11)
                }
            }
            Text {
                visible: table.wide
                x: table.atMount
                anchors.verticalCenter: parent.verticalCenter
                width: table.atSize - x - 10
                elide: Text.ElideMiddle
                text: item.part.group || item.part.mountpoints[0] || (item.part.busy && !item.empty && item.part.type !== "extended" ? qsTr("active") : "")
                textFormat: Text.PlainText
                color: item.part.busy ? Theme.text : Theme.dim
                font.pixelSize: Theme.px(12)
            }
            Column {
                x: table.atSize
                anchors.verticalCenter: parent.verticalCenter
                width: (table.flags ? table.atFlags : table.width - 6) - x - 14
                spacing: 4
                Item {
                    width: parent.width
                    height: size.implicitHeight
                    Text { id: size; text: Disks.size(item.part.size); color: item.empty ? Theme.dim : Theme.text; font.pixelSize: Theme.px(13) }
                    Text {
                        visible: item.measured && parent.width - size.width > Theme.px(34)
                        anchors { right: parent.right; baseline: size.baseline }
                        text: Disks.percent(item.part.used, item.part.size)
                        color: Theme.dim
                        font.pixelSize: Theme.px(11)
                    }
                }
                Rectangle {
                    visible: item.measured
                    width: parent.width
                    height: 4
                    radius: 2
                    color: Theme.line
                    Rectangle {
                        height: 4
                        radius: 2
                        width: Math.max(4, parent.width * Math.min(1, item.part.used / item.part.size))
                        color: item.part.used > item.part.size * 0.93 ? Theme.danger : Disks.color(item.part.fs)
                    }
                }
            }
            Text {
                visible: table.flags
                x: table.atFlags
                anchors.verticalCenter: parent.verticalCenter
                width: table.width - x - 10
                elide: Text.ElideRight
                text: item.part.flags.join(", ")
                textFormat: Text.PlainText
                color: Theme.dim
                font.pixelSize: Theme.px(11)
            }
            MouseArea {
                id: area
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onPressed: mouse => {
                    table.app.pick(item.part);
                    if (mouse.button === Qt.RightButton)
                        table.app.partitionMenu(item.mapToItem(null, mouse.x, mouse.y));
                }
                onDoubleClicked: mouse => { if (mouse.button === Qt.LeftButton) table.app.main() }
            }
        }
    }
}
