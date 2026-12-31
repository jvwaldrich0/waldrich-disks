// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The operations that wait to be applied.
Rectangle {
    id: drawer
    required property var app
    required property Link link
    property bool open: false
    property real most: 132 // of the list
    readonly property int count: link.operations.length
    height: count ? 16 + Theme.px(32) + (open ? list.height + 6 : 0) : 0
    visible: count > 0
    clip: true
    radius: 16
    color: Theme.dark ? Qt.rgba(1, 1, 1, 0.055) : Qt.rgba(1, 1, 1, 0.6)
    border.color: Theme.line
    onCountChanged: if (count) list.positionViewAtEnd()

    MouseArea {
        width: parent.width
        height: 16 + Theme.px(32)
        onClicked: drawer.open = !drawer.open
    }
    Glyph {
        x: 14
        y: 8 + (Theme.px(32) - height) / 2
        size: Theme.px(16)
        name: drawer.open ? "keyboard-arrow-down" : "keyboard-arrow-right"
        color: Theme.dim
    }
    Text {
        x: 22 + Theme.px(16)
        y: 8
        width: buttons.x - x - 10
        height: Theme.px(32)
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        text: drawer.open || drawer.count > 1 ? (drawer.count === 1 ? qsTr("1 operation pending") : qsTr("%1 operations pending").arg(drawer.count)) : drawer.link.operations[0]?.text ?? ""
        textFormat: Text.PlainText
        color: Theme.text
        font.pixelSize: Theme.px(13)
        font.weight: Font.Medium
    }
    Row {
        id: buttons
        anchors { right: parent.right; rightMargin: 8 }
        y: 8
        spacing: 6
        GlyphButton { anchors.verticalCenter: parent.verticalCenter; glyph: "undo"; label: qsTr("Undo the last operation"); onClicked: drawer.app.undo() }
        GlyphButton { anchors.verticalCenter: parent.verticalCenter; glyph: "delete-sweep"; label: qsTr("Clear all operations"); onClicked: drawer.app.clear() }
        PillButton { activeFocusOnTab: !drawer.app.sheetOpen; text: qsTr("Apply"); glyph: "check"; primary: true; onClicked: drawer.app.apply() }
    }
    ListView {
        id: list
        x: 12
        y: 14 + Theme.px(32)
        width: parent.width - 24
        height: Math.min(contentHeight, Theme.px(132), Math.max(Theme.px(26), drawer.most))
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: drawer.link.operations
        delegate: Item {
            id: item
            required property int index
            required property var modelData
            width: list.width
            height: Math.max(Theme.px(26), text.implicitHeight + 8)
            Text { x: 4; y: 4; width: Theme.px(18); text: item.index + 1; color: Theme.faint; font.pixelSize: Theme.px(12) }
            Text {
                id: text
                x: 8 + Theme.px(18)
                y: 4
                width: parent.width - x - 4
                wrapMode: Text.Wrap
                text: item.modelData.text
                textFormat: Text.PlainText
                color: Theme.text
                font.pixelSize: Theme.px(12)
            }
        }
    }
}
