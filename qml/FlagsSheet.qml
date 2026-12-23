// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The flags of a partition. The only change that goes to the disk at once, as in GParted.
Sheet {
    id: sheet
    required property var app
    required property Link link
    property var part: null
    property string device
    property var flags: []
    property string warning
    property bool dirty: false
    property bool waiting: false
    glyph: "flag"
    cardWidth: 480
    title: qsTr("Flags of %1").arg(part ? Disks.title(part) : "")
    subtitle: qsTr("Written to the disk as soon as you change them")
    onAccepted: dismiss()
    onDismissed: if (dirty) link.send("refresh")

    function show(part) {
        sheet.part = part;
        device = app.device.path;
        dirty = false;
        ask({});
    }
    function ask(data) {
        waiting = true;
        link.request("flags", device, part.index, data, reply => {
            waiting = false;
            if (!reply.flags)
                return;
            flags = reply.flags;
            warning = reply.warning;
            open = true;
        });
    }
    Flickable {
        width: parent.width
        height: Math.min(contentHeight, 320)
        contentHeight: grid.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Grid {
            id: grid
            width: parent.width
            columns: 2
            spacing: 4
            Repeater {
                model: sheet.flags
                Rectangle {
                    id: item
                    required property var modelData
                    width: (grid.width - 4) / 2
                    height: 34
                    radius: 10
                    color: area.containsMouse ? Theme.hover : "transparent"
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: modelData.name
                    Accessible.checked: modelData.on
                    Accessible.onPressAction: area.clicked(null)
                    Rectangle {
                        x: 10
                        anchors.verticalCenter: parent.verticalCenter
                        width: 18
                        height: 18
                        radius: 6
                        color: item.modelData.on ? Theme.accent : "transparent"
                        border.width: item.modelData.on ? 0 : 1.5
                        border.color: Theme.faint
                        Glyph { visible: item.modelData.on; anchors.centerIn: parent; name: "check"; size: 14; color: "#ffffff" }
                    }
                    Text { x: 38; anchors.verticalCenter: parent.verticalCenter; text: item.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 13 }
                    MouseArea {
                        id: area
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !sheet.waiting
                        onClicked: {
                            sheet.dirty = true;
                            sheet.ask({ flag: item.modelData.name, state: !item.modelData.on });
                        }
                    }
                }
            }
        }
    }
    Text {
        visible: text !== ""
        width: parent.width
        wrapMode: Text.Wrap
        text: sheet.warning
        textFormat: Text.PlainText
        color: Theme.warning
        font.pixelSize: 12
    }
    buttons: [ PillButton { text: qsTr("Close"); primary: true; onClicked: sheet.dismiss() } ]
}
