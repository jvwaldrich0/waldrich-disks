// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// What can be done with the chosen partition, in a black pill as a small Waldrich Island.
Rectangle {
    id: pill
    required property var app
    readonly property var shown: app.actions.filter(a => a.pill)
    readonly property int cell: Math.min(Theme.px(66), (app.width - app.sideWidth - app.panelWidth - 48) / Math.max(1, shown.length))
    width: shown.length * cell + 12
    height: Theme.px(54)
    radius: height / 2
    color: Theme.dark ? "#0b0b0d" : "#1d1d20"
    border.color: Qt.rgba(1, 1, 1, 0.1)
    Behavior on width { NumberAnimation { duration: Theme.calm; easing.type: Easing.OutCubic } }

    Row {
        x: 6
        y: (pill.height - height) / 2
        Repeater {
            model: pill.shown
            Rectangle {
                id: item
                required property var modelData
                readonly property color ink: modelData.danger ? "#ff6961" : "#f5f5f7"
                width: pill.cell
                height: Theme.px(44)
                radius: height / 2
                opacity: modelData.off ? 0.32 : 1
                color: !modelData.off && area.containsMouse ? Qt.rgba(1, 1, 1, area.pressed ? 0.2 : 0.12) : "transparent"
                Accessible.role: Accessible.Button
                Accessible.name: modelData.name
                Accessible.onPressAction: if (!modelData.off) modelData.run()
                Glyph {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Theme.px(6)
                    size: Theme.px(18)
                    name: item.modelData.glyph
                    color: item.ink
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(implicitWidth, parent.width - 4)
                    elide: Text.ElideRight
                    y: Theme.px(26)
                    text: item.modelData.short ?? item.modelData.name
                    color: Qt.alpha(item.ink, 0.8)
                    font.pixelSize: Theme.px(10)
                }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: if (!item.modelData.off) item.modelData.run(item.mapToItem(null, 0, -8))
                }
            }
        }
    }
}
