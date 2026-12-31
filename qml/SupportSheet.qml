// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// What can be done with each file system, with the programs that are installed.
Sheet {
    id: sheet
    required property Link link
    glyph: "database"
    cardWidth: Theme.px(780)
    title: qsTr("What each file system can do")
    subtitle: qsTr("It depends on the programs that are installed")
    light: true
    onAccepted: dismiss()
    readonly property var columns: [["create", qsTr("Create")], ["grow", qsTr("Grow")], ["shrink", qsTr("Shrink")], ["move", qsTr("Move")], ["copy", qsTr("Copy")],
        ["check", qsTr("Check")], ["label", qsTr("Label")], ["uuid", "UUID"]]
    readonly property bool roomy: list.width - start - 8 * cell > Theme.px(90) // else what it needs goes below the name
    readonly property real start: Math.min(Theme.px(130), list.width * 0.25)
    readonly property real cell: Math.min(Theme.px(56), (list.width - start - 10) / 8)
    Item {
        width: parent.width
        height: Theme.px(16)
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
                font.pixelSize: Theme.px(11)
            }
        }
        Text { visible: sheet.roomy; x: sheet.start + 8 * sheet.cell + 10; text: qsTr("Needs"); color: Theme.dim; font.pixelSize: Theme.px(11) }
    }
    ListView {
        id: list
        width: parent.width
        height: Math.min(contentHeight, Math.max(Theme.px(120), sheet.height - Theme.px(260)))
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: sheet.link.systems
        delegate: Rectangle {
            id: item
            required property int index
            required property var modelData
            width: list.width
            height: Theme.px(28) + (sheet.roomy ? 0 : Theme.px(16))
            radius: 8
            color: index % 2 ? "transparent" : Theme.row
            Rectangle { x: 8; y: (Theme.px(28) - height) / 2; width: Theme.px(10); height: width; radius: 4; color: Disks.color(item.modelData.fs) }
            Text { x: 16 + Theme.px(10); y: (Theme.px(28) - height) / 2; text: item.modelData.name; color: Theme.text; font.pixelSize: Theme.px(13) }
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
                    height: Theme.px(28)
                    Row {
                        anchors.centerIn: parent
                        spacing: 1
                        Glyph { visible: item.modelData[mark.key]; name: "check"; size: Theme.px(15); color: Theme.good }
                        Glyph { visible: mark.online; name: "play-arrow"; size: Theme.px(13); color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                        Text { visible: !item.modelData[mark.key] && !mark.online; text: "–"; color: Theme.faint; font.pixelSize: Theme.px(13) }
                    }
                }
            }
            Text {
                x: sheet.roomy ? sheet.start + 8 * sheet.cell + 10 : 16 + Theme.px(10)
                y: sheet.roomy ? (Theme.px(28) - height) / 2 : Theme.px(25)
                width: parent.width - x - 6
                elide: Text.ElideRight
                text: item.modelData.software
                textFormat: Text.PlainText
                color: Theme.dim
                font.pixelSize: Theme.px(11)
            }
        }
    }
    Row {
        spacing: 4
        Glyph { name: "play-arrow"; size: Theme.px(14); color: Theme.accent }
        Text { text: qsTr("also while it is mounted"); color: Theme.dim; font.pixelSize: Theme.px(11) }
    }
    buttons: [
        PillButton { text: qsTr("Search for programs again"); glyph: "refresh"; onClicked: sheet.link.send("rescan") },
        PillButton { text: qsTr("Close"); primary: true; onClicked: sheet.dismiss() }
    ]
}
