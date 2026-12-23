// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// What can be done with each file system, with the programs that are installed.
Sheet {
    id: sheet
    required property Link link
    glyph: "database"
    cardWidth: 780
    title: qsTr("What each file system can do")
    subtitle: qsTr("It depends on the programs that are installed")
    light: true
    onAccepted: dismiss()
    readonly property var columns: [["create", qsTr("Create")], ["grow", qsTr("Grow")], ["shrink", qsTr("Shrink")], ["move", qsTr("Move")], ["copy", qsTr("Copy")],
        ["check", qsTr("Check")], ["label", qsTr("Label")], ["uuid", "UUID"]]
    readonly property real start: 130
    readonly property real cell: 56
    Item {
        width: parent.width
        height: 16
        Repeater {
            model: sheet.columns
            Text {
                required property int index
                required property var modelData
                x: sheet.start + index * sheet.cell
                width: sheet.cell
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: modelData[1]
                color: Theme.dim
                font.pixelSize: 11
            }
        }
        Text { x: sheet.start + 8 * sheet.cell + 10; text: qsTr("Needs"); color: Theme.dim; font.pixelSize: 11 }
    }
    ListView {
        id: list
        width: parent.width
        height: Math.min(contentHeight, sheet.height - 260)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: sheet.link.systems
        delegate: Rectangle {
            id: item
            required property int index
            required property var modelData
            width: list.width
            height: 28
            radius: 8
            color: index % 2 ? "transparent" : Theme.row
            Rectangle { x: 8; anchors.verticalCenter: parent.verticalCenter; width: 10; height: 10; radius: 4; color: Disks.color(item.modelData.fs) }
            Text { x: 26; anchors.verticalCenter: parent.verticalCenter; text: item.modelData.name; color: Theme.text; font.pixelSize: 13 }
            Repeater {
                model: sheet.columns
                Item {
                    id: mark
                    required property int index
                    required property var modelData
                    readonly property string key: modelData[0]
                    readonly property bool online: key === "grow" && item.modelData.onlineGrow || key === "shrink" && item.modelData.onlineShrink || key === "label" && item.modelData.onlineLabel
                    x: sheet.start + index * sheet.cell
                    width: sheet.cell
                    height: 28
                    Row {
                        anchors.centerIn: parent
                        spacing: 1
                        Glyph { visible: item.modelData[mark.key]; name: "check"; size: 15; color: Theme.good }
                        Glyph { visible: mark.online; name: "play-arrow"; size: 13; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                        Text { visible: !item.modelData[mark.key] && !mark.online; text: "–"; color: Theme.faint; font.pixelSize: 13 }
                    }
                }
            }
            Text {
                x: sheet.start + 8 * sheet.cell + 10
                width: parent.width - x - 6
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight
                text: item.modelData.software
                textFormat: Text.PlainText
                color: Theme.dim
                font.pixelSize: 11
            }
        }
    }
    Row {
        spacing: 4
        Glyph { name: "play-arrow"; size: 14; color: Theme.accent }
        Text { text: qsTr("also while it is mounted"); color: Theme.dim; font.pixelSize: 11 }
    }
    buttons: [
        PillButton { text: qsTr("Search for programs again"); glyph: "refresh"; onClicked: sheet.link.send("rescan") },
        PillButton { text: qsTr("Close"); primary: true; onClicked: sheet.dismiss() }
    ]
}
