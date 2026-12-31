// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A new partition table, which erases the disk at once.
Sheet {
    id: sheet
    required property var app
    required property Link link
    property string device
    property var types: []
    property int type: 0
    glyph: "warning"
    tint: Theme.danger
    title: qsTr("Erase all of %1?").arg(app.device?.model || device)
    subtitle: Disks.short(device) + " · " + Disks.size(app.device?.size ?? 0)
    function show() {
        device = app.device.path;
        link.request("tables", device, [], {}, reply => {
            if (!reply.types)
                return;
            types = reply.types;
            type = Math.max(0, types.indexOf(reply.preferred));
            open = true;
        });
    }
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        lineHeight: 1.15
        text: qsTr("A new partition table replaces the one that is there. It is written now, without waiting for Apply, and everything on this disk is lost.")
        color: Theme.text
        font.pixelSize: Theme.px(13)
    }
    SelectBox {
        width: parent.width
        label: qsTr("Type of the new table")
        picker: sheet.app.picker
        items: sheet.types.map(t => ({ name: t, symbol: t === "gpt" ? qsTr("for most computers") : t === "msdos" ? qsTr("MBR, for older ones and up to 2 TiB") : "" }))
        current: sheet.type
        onPicked: i => sheet.type = i
    }
    buttons: [
        PillButton { text: qsTr("Cancel"); primary: true; onClicked: sheet.dismiss() },
        PillButton {
            text: qsTr("Erase and create")
            danger: true
            onClicked: {
                sheet.open = false;
                sheet.link.act("tables", sheet.device, [], { type: sheet.types[sheet.type] });
            }
        }
    ]
}
