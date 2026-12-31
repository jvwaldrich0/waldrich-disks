// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Shapes

// The disk as a bar of glass, with each partition in its place and how full it is.
Item {
    id: map
    required property var app
    property var device
    implicitHeight: Theme.px(92)

    // As wide as its part of the disk, but never too thin to be seen and clicked
    function widths(parts, room, least) {
        const needs = parts.map(p => least(p));
        let free = room, open = parts.map((p, i) => i), sizes = parts.map(() => 0);
        for (;;) {
            const bytes = open.reduce((sum, i) => sum + parts[i].size, 0);
            const small = open.filter(i => bytes <= 0 || free * parts[i].size / bytes < needs[i]);
            if (!small.length) {
                for (const i of open)
                    sizes[i] = free * parts[i].size / bytes;
                return sizes;
            }
            for (const i of small) {
                sizes[i] = needs[i];
                free -= needs[i];
            }
            open = open.filter(i => !small.includes(i));
            if (!open.length)
                return sizes;
        }
    }
    readonly property int least: Math.min(30, width / Math.max(1, Disks.flat(device).length) - 4)
    function room(p) {
        return p.logicals?.length ? p.logicals.length * (least + 3) + 10 : least;
    }

    component Segment: Item {
        id: segment
        property var part
        property bool inside: false
        readonly property bool empty: Disks.empty(part)
        readonly property bool holder: part.type === "extended"
        readonly property bool on: map.app.partition !== null && Disks.same(map.app.partition.index, part.index)
        readonly property color tint: Disks.color(part.fs)
        readonly property real round: Math.min(inside ? 8 : 12, width / 2.6)
        Accessible.role: Accessible.Button
        Accessible.name: Disks.title(part) + " " + part.fsText + " " + Disks.size(part.size)
        Accessible.onPressAction: map.app.pick(part)

        Rectangle {
            visible: !segment.empty
            anchors.fill: parent
            radius: segment.round
            color: Qt.alpha(segment.tint, segment.holder ? 0.14 : area.containsMouse ? 0.42 : 0.32)
            border.color: Qt.alpha(segment.tint, segment.holder ? 0.5 : 0.35)
        }
        Item { // what is used
            visible: !segment.empty && !segment.holder && !(segment.part.encrypted && !segment.part.open) && segment.part.used > 0
            clip: true
            height: parent.height
            width: Math.max(4, parent.width * segment.part.used / segment.part.size)
            Rectangle {
                width: segment.width
                height: parent.height
                radius: segment.round
                color: Qt.alpha(segment.tint, Theme.dark ? 0.62 : 0.75)
            }
        }
        Shape {
            visible: segment.empty
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeWidth: 1.2
                strokeColor: area.containsMouse ? Theme.dim : Theme.faint
                strokeStyle: ShapePath.DashLine
                dashPattern: [3.5, 3]
                fillColor: Theme.action
                PathRectangle { x: 0.6; y: 0.6; width: Math.max(1, segment.width - 1.2); height: Math.max(1, segment.height - 1.2); radius: segment.round }
            }
        }
        Column {
            visible: !segment.holder && segment.width > Theme.px(54) && segment.height > Theme.px(40)
            anchors { left: parent.left; right: parent.right; margins: 10; verticalCenter: parent.verticalCenter }
            spacing: 1
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: segment.part.label || Disks.title(segment.part)
                textFormat: Text.PlainText
                color: segment.empty ? Theme.dim : Theme.text
                font.pixelSize: Theme.px(12)
                font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: (segment.empty ? "" : segment.part.fsText + " · ") + Disks.size(segment.part.size)
                textFormat: Text.PlainText
                color: segment.empty ? Theme.dim : Qt.alpha(Theme.text, 0.78)
                font.pixelSize: Theme.px(11)
            }
        }
        Rectangle {
            visible: segment.on
            anchors { fill: parent; margins: -3 }
            radius: segment.round + 3
            color: "transparent"
            border.width: 2
            border.color: Theme.dark ? "#ffffff" : Theme.accent
        }
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPressed: mouse => {
                map.app.pick(segment.part);
                if (mouse.button === Qt.RightButton)
                    map.app.partitionMenu(segment.mapToItem(null, mouse.x, mouse.y));
            }
            onDoubleClicked: mouse => { if (mouse.button === Qt.LeftButton) map.app.main() }
        }
        Tip {
            shown: area.containsMouse && segment.width <= Theme.px(90)
            text: Disks.title(segment.part) + " · " + (segment.empty ? "" : segment.part.fsText + " · ") + Disks.size(segment.part.size)
        }
    }

    Row {
        id: row
        anchors.fill: parent
        spacing: 5
        readonly property var parts: map.device?.partitions ?? []
        readonly property var sizes: map.widths(parts, width - spacing * Math.max(0, parts.length - 1), map.room)
        Repeater {
            model: row.parts
            Segment {
                id: outer
                required property int index
                required property var modelData
                part: modelData
                width: row.sizes[index] ?? 0
                height: row.height
                Row {
                    id: nest
                    anchors { fill: parent; margins: 6 }
                    spacing: 5
                    readonly property var parts: outer.modelData.logicals ?? []
                    readonly property var sizes: map.widths(parts, width - spacing * Math.max(0, parts.length - 1), () => map.least)
                    Repeater {
                        model: nest.parts
                        Segment {
                            required property int index
                            required property var modelData
                            part: modelData
                            inside: true
                            width: nest.sizes[index] ?? 0
                            height: nest.height
                        }
                    }
                }
            }
        }
    }
}
