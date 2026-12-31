// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// Everything that is known about the chosen partition, or about the disk.
Item {
    id: panel
    required property var app
    readonly property var part: app.partition
    readonly property var disk: app.device
    readonly property bool empty: part ? Disks.empty(part) : true

    readonly property var rows: {
        const lines = [];
        const add = (name, value) => { if (value !== undefined && value !== null && value !== "" && value !== -1) lines.push({ name: name, value: String(value) }); };
        const head = name => lines.push({ head: name });
        const share = (value, whole) => value >= 0 ? `${Disks.size(value)} (${Disks.percent(value, whole)})` : "";
        if (part) {
            const closed = part.encrypted && !part.open;
            if (!empty && !closed && part.type !== "extended") {
                head(qsTr("File system"));
                add(qsTr("Type"), part.fsText);
                add(qsTr("Label"), part.label);
                add("UUID", part.uuid);
                add(qsTr("Status"), Disks.plain(part.status));
                add(qsTr("Used"), share(part.used, part.size));
                add(qsTr("Free"), share(part.unused, part.size));
                if (part.lost > 0)
                    add(qsTr("Outside of the file system"), share(part.lost, part.size));
                add(qsTr("Volume group"), part.group);
                add(qsTr("Members"), part.members.join("\n"));
                add(qsTr("Logical volumes"), part.volumes.join("\n"));
                if (part.mountpoints.length > 1)
                    add(qsTr("Mounted on"), part.mountpoints.join("\n"));
            }
            if (part.encrypted) {
                head(qsTr("Encryption"));
                add(qsTr("State"), part.open ? qsTr("Unlocked") : qsTr("Locked"));
                add(qsTr("Path"), part.luksPath);
                add("UUID", part.luksUuid);
            }
            head(qsTr("Partition"));
            if (!empty) {
                add(qsTr("Path"), part.path);
                add(qsTr("Name"), part.name);
                add(qsTr("Flags"), part.flags.join(", "));
            }
            add(qsTr("Kind"), part.typeText);
            add(qsTr("Size"), Disks.size(part.size));
            add(qsTr("First sector"), Disks.number(part.start));
            add(qsTr("Last sector"), Disks.number(part.end));
            add(qsTr("Sectors"), Disks.number(part.sectors));
        }
        if (disk) {
            head(qsTr("Disk"));
            add(qsTr("Model"), disk.model);
            add(qsTr("Serial"), disk.serial);
            add(qsTr("Path"), disk.path);
            add(qsTr("Partition table"), Disks.table(disk.table));
            add(qsTr("Size"), Disks.size(disk.size));
            add(qsTr("Total sectors"), Disks.number(disk.length));
            add(qsTr("Sector size"), Disks.size(disk.sectorSize));
            add(qsTr("Heads"), Disks.number(disk.heads));
            add(qsTr("Sectors/track"), Disks.number(disk.sectors));
            add(qsTr("Cylinders"), Disks.number(disk.cylinders));
        }
        return lines;
    }

    Text {
        x: 16
        y: 17
        width: parent.width - 32
        elide: Text.ElideRight
        text: panel.part ? Disks.title(panel.part) : panel.disk?.model ?? ""
        textFormat: Text.PlainText
        color: Theme.text
        font.pixelSize: Theme.px(15)
        font.weight: Font.DemiBold
    }
    Flickable {
        id: view
        anchors { fill: parent; topMargin: 30 + Theme.px(18); bottomMargin: 8 }
        clip: true
        contentHeight: column.height + 12
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: column
            x: 16
            width: view.width - 32
            spacing: 9

            Repeater {
                model: panel.part?.messages ?? []
                Rectangle {
                    id: note
                    required property string modelData
                    width: column.width
                    height: words.implicitHeight + 20
                    radius: 12
                    color: Qt.alpha(Theme.warning, 0.14)
                    TextEdit {
                        id: words
                        x: 10
                        y: 10
                        width: parent.width - 20
                        readOnly: true
                        selectByMouse: true
                        wrapMode: Text.Wrap
                        text: Disks.plain(note.modelData)
                        textFormat: TextEdit.PlainText
                        color: Theme.text
                        selectionColor: Qt.alpha(Theme.accent, 0.5)
                        font.pixelSize: Theme.px(11)
                    }
                }
            }
            Repeater {
                model: panel.rows
                Item {
                    id: line
                    required property int index
                    required property var modelData
                    readonly property bool long: (modelData.value ?? "").length > 17 || (modelData.value ?? "").includes("\n")
                    width: column.width
                    height: modelData.head ? Theme.px(18) + (index > 0 ? 8 : 0) : long ? value.y + value.implicitHeight : Math.max(name.implicitHeight, value.implicitHeight)
                    Text {
                        visible: !!line.modelData.head
                        anchors.bottom: parent.bottom
                        text: line.modelData.head ?? ""
                        color: Theme.text
                        font.pixelSize: Theme.px(12)
                        font.weight: Font.DemiBold
                    }
                    Text {
                        id: name
                        width: line.long ? parent.width : parent.width * 0.5
                        elide: Text.ElideRight
                        text: line.modelData.name ?? ""
                        color: Theme.dim
                        font.pixelSize: Theme.px(12)
                    }
                    TextEdit { // to be copied
                        id: value
                        anchors.right: parent.right
                        y: line.long ? name.implicitHeight + 1 : 0
                        width: line.long ? parent.width : Math.min(implicitWidth, parent.width * 0.62)
                        readOnly: true
                        selectByMouse: true
                        wrapMode: Text.WrapAnywhere
                        text: line.modelData.value ?? ""
                        textFormat: TextEdit.PlainText
                        color: Theme.text
                        selectionColor: Qt.alpha(Theme.accent, 0.5)
                        font.pixelSize: Theme.px(line.long ? 11 : 12)
                    }
                }
            }
        }
    }
}
