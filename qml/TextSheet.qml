// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The label of a file system, or the name of a partition.
Sheet {
    id: sheet
    property string label
    property var done: null
    glyph: "edit"
    first: box.input
    onAccepted: save()

    function show(title, subtitle, label, value, length, done) {
        sheet.title = title;
        sheet.subtitle = subtitle;
        sheet.label = label;
        sheet.done = done;
        box.input.maximumLength = Math.max(1, length);
        box.text = value;
        open = true;
    }
    function save() {
        open = false;
        done(box.text);
    }
    TextBox { id: box; width: parent.width; label: sheet.label; onAccepted: sheet.save() }
    buttons: [
        PillButton { text: qsTr("Cancel"); onClicked: sheet.dismiss() },
        PillButton { text: qsTr("Add"); primary: true; onClicked: sheet.save() }
    ]
}
