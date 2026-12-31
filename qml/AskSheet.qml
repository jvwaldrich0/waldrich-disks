// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// What the engine tells or asks, and the questions of the window itself.
Sheet {
    id: sheet
    property var question: ({})
    property var done: null
    readonly property string kind: question.kind ?? "info"
    readonly property bool secret: kind === "password"
    glyph: ({ warning: "warning", error: "error", password: "lock", question: "info", info: "info" })[kind] ?? "info"
    tint: kind === "error" ? Theme.danger : kind === "warning" ? Theme.warning : Theme.accent
    title: Disks.plain(question.title)
    first: secret ? box.input : null
    onAccepted: if (!question.confirm && !question.buttons) answer(secret ? box.text : "ok")
    onDismissed: finish("")

    function show(question, done) {
        sheet.question = question;
        sheet.done = done;
        box.text = "";
        open = false;
        open = true;
    }
    function answer(value) {
        open = false;
        finish(value);
    }
    function finish(value) {
        const callback = done;
        done = null;
        box.text = "";
        if (callback)
            callback(value);
    }

    Flickable {
        visible: words.text !== ""
        width: parent.width
        height: visible ? Math.min(words.implicitHeight, Theme.px(260)) : 0
        contentHeight: words.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Text {
            id: words
            width: parent.width
            wrapMode: Text.Wrap
            lineHeight: 1.12
            text: Disks.plain(sheet.question.text)
            textFormat: Text.PlainText
            color: Theme.text
            font.pixelSize: Theme.px(13)
        }
    }
    Log { visible: text !== ""; width: parent.width; height: visible ? Math.min(implicitHeight, Theme.px(150)) : 0; text: Disks.plain(sheet.question.log) }
    Text {
        visible: text !== ""
        width: parent.width
        wrapMode: Text.Wrap
        text: Disks.plain(sheet.question.error)
        color: Theme.danger
        font.pixelSize: Theme.px(12)
    }
    TextBox { id: box; visible: sheet.secret; width: parent.width; secret: true; label: qsTr("Passphrase"); onAccepted: sheet.answer(text) }

    buttons: [
        PillButton { visible: sheet.secret || !!sheet.question.confirm; text: qsTr("Cancel"); onClicked: sheet.dismiss() },
        Row {
            spacing: 8
            visible: !!sheet.question.buttons
            Repeater {
                model: sheet.question.buttons ?? []
                PillButton {
                    required property var modelData
                    required property int index
                    text: modelData.label.replace(/_/g, "")
                    primary: modelData.primary ?? index === (sheet.question.buttons.length - 1)
                    danger: !!modelData.danger
                    onClicked: sheet.answer(modelData.id)
                }
            }
        },
        PillButton {
            visible: !sheet.question.buttons
            primary: true
            danger: sheet.question.confirm === "delete"
            text: sheet.question.confirm === "delete" ? qsTr("Delete") : sheet.secret ? qsTr("Unlock") : sheet.question.confirmText ?? "OK"
            onClicked: sheet.answer(sheet.secret ? box.text : sheet.question.confirm ? "yes" : "ok")
        }
    ]
}
