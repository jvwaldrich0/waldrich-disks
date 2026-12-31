// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

Sheet {
    id: sheet
    required property Link link
    title: "Disks " + Qt.application.version
    subtitle: Qt.application.displayName
    light: true
    onAccepted: dismiss()
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        lineHeight: 1.15
        text: qsTr("The window is new; the work on the disks is done by the engine of GParted %1, by Bart Hakvoort, Curtis Gedak, Mike Fleetwood and many others.").arg("1.8.1")
            + "\n\n" + qsTr("Free software, under the GNU GPL version 3 or later. It comes without any warranty: keep a copy of what matters before changing partitions.")
        color: Theme.text
        font.pixelSize: Theme.px(13)
    }
    Log { visible: text !== ""; width: parent.width; height: visible ? Math.min(implicitHeight, Theme.px(120)) : 0; text: Disks.plain(sheet.link.hello.details) }
    buttons: [
        PillButton { text: "gparted.org"; glyph: "open-in-new"; onClicked: Qt.openUrlExternally("https://gparted.org") },
        PillButton { text: qsTr("Close"); primary: true; onClicked: sheet.dismiss() }
    ]
}
