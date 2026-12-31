// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// What a command said, to be read and copied.
Rectangle {
    id: log
    property alias text: words.text
    implicitHeight: words.implicitHeight + 20
    radius: 12
    color: Theme.dark ? Qt.rgba(0, 0, 0, 0.3) : Qt.rgba(0, 0, 0, 0.05)
    Flickable {
        anchors { fill: parent; margins: 10 }
        contentHeight: words.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        TextEdit {
            id: words
            width: parent.width
            readOnly: true
            selectByMouse: true
            wrapMode: Text.WrapAnywhere
            textFormat: TextEdit.PlainText
            color: Theme.text
            selectionColor: Qt.alpha(Theme.accent, 0.5)
            font.family: "monospace"
            font.pixelSize: Theme.px(11)
        }
    }
}
