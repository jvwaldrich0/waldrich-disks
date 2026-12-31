// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The work on the disks, step by step, and how it ended.
Sheet {
    id: sheet
    required property var app
    required property Link link
    property var operations: []
    property var marks: []
    property int current: 0
    property string step
    property string text
    property real fraction: -1
    property bool details: false
    property var result: null
    property int cancelling: 0 // 1 after it was asked, 2 when it can be forced
    property int countdown: 0
    readonly property bool running: result === null
    property url saved
    dismissable: !running
    cardWidth: Theme.px(details ? 720 : 520)
    glyph: running ? "schedule" : result.success ? "check-circle" : result.cancelled ? "cancel" : "error"
    tint: running ? Theme.accent : result.success ? (result.warnings ? Theme.warning : Theme.good) : result.cancelled ? Theme.warning : Theme.danger
    title: running ? (cancelling ? qsTr("Cancelling…") : qsTr("Applying…")) : result.success ? qsTr("All done") : result.cancelled ? qsTr("Cancelled") : qsTr("It stopped with an error")
    subtitle: running ? (cancelling ? qsTr("What was moved goes back to its place. Wait for it, if you can") : qsTr("Don't turn the computer off")) : result.success
        ? (result.warnings === 1 ? qsTr("With 1 warning, in the details") : result.warnings ? qsTr("With %1 warnings, in the details").arg(result.warnings) : "")
        : qsTr("%1 of %2 operations were applied").arg(result.done).arg(operations.length)
    onAccepted: dismiss()

    Connections {
        target: sheet.link
        function onStarted(event) {
            sheet.operations = event.operations;
            sheet.marks = event.operations.map(() => 0);
            sheet.current = 0;
            sheet.step = sheet.text = "";
            sheet.fraction = -1;
            sheet.result = null;
            sheet.cancelling = 0;
            sheet.saved = "";
            sheet.details = false;
            steps.clear();
            sheet.open = true;
        }
        function onProgressed(event) {
            sheet.current = event.operation;
            sheet.step = event.step;
            sheet.text = event.text;
            sheet.fraction = event.fraction;
            let states = null;
            for (const item of event.items) {
                if (!item.path.includes(":")) {
                    states = states ?? sheet.marks.slice();
                    states[Number(item.path)] = item.status;
                }
                sheet.put(item);
            }
            if (states)
                sheet.marks = states;
        }
        function onApplied(event) {
            sheet.result = event;
            if (!event.success && !event.cancelled)
                sheet.details = true;
        }
    }
    ListModel { id: steps }
    function compare(a, b) {
        const x = a.split(":"), y = b.split(":");
        for (let i = 0; i < x.length && i < y.length; ++i)
            if (x[i] !== y[i])
                return Number(x[i]) - Number(y[i]);
        return x.length - y.length;
    }
    function put(item) { // new ones come almost always at the end
        let at = steps.count;
        while (at > 0 && compare(steps.get(at - 1).path, item.path) > 0)
            --at;
        const row = { path: item.path, words: item.text, output: item.output, status: item.status, elapsed: item.elapsed, depth: item.path.split(":").length - 1 };
        if (at > 0 && steps.get(at - 1).path === item.path)
            steps.set(at - 1, row);
        else
            steps.insert(at, row);
    }
    Timer {
        running: sheet.cancelling === 1 && sheet.running
        repeat: true
        interval: 1000
        onTriggered: if (--sheet.countdown <= 0) sheet.cancelling = 2
    }
    function cancel() {
        if (cancelling === 0) {
            cancelling = 1;
            countdown = 5;
            link.send("cancel", { force: false });
        } else {
            force.show({ kind: "warning", title: qsTr("Force it to stop?"), text: qsTr("Stopping an operation halfway can damage the file system severely, and the files in it may be lost."),
                buttons: [{ id: "stop", label: qsTr("Force"), danger: true, primary: false }, { id: "", label: qsTr("Keep going"), primary: true }] },
                answer => { if (answer === "stop" && sheet.running) link.send("cancel", { force: true }); });
        }
    }

    component Mark: Item {
        property int status
        width: Theme.px(16)
        height: width
        Glyph {
            visible: parent.status > 1
            anchors.centerIn: parent
            size: Theme.px(16)
            name: parent.status === 2 ? "check-circle" : parent.status === 3 ? "error" : parent.status === 5 ? "warning" : "info"
            color: parent.status === 2 ? Theme.good : parent.status === 3 ? Theme.danger : parent.status === 5 ? Theme.warning : Theme.dim
        }
        Rectangle { visible: parent.status < 2; anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: parent.status === 1 ? Theme.accent : Theme.line }
    }

    ListView { // the operations
        id: summary
        visible: !sheet.details
        width: parent.width
        height: visible ? Math.min(contentHeight, Theme.px(220)) : 0
        clip: true
        spacing: 8
        boundsBehavior: Flickable.StopAtBounds
        model: sheet.operations
        currentIndex: sheet.current
        highlightMoveDuration: 0
        delegate: Item {
            id: item
            required property int index
            required property string modelData
            width: summary.width
            height: Math.max(Theme.px(18), name.implicitHeight)
            Mark { status: sheet.marks[item.index] ?? 0 }
            Text {
                id: name
                x: 10 + Theme.px(16)
                width: parent.width - x
                wrapMode: Text.Wrap
                text: item.modelData
                textFormat: Text.PlainText
                color: (sheet.marks[item.index] ?? 0) === 0 ? Theme.dim : Theme.text
                font.pixelSize: Theme.px(13)
            }
        }
    }
    Rectangle { // each step, as GParted tells it
        visible: sheet.details
        width: parent.width
        height: visible ? Math.min(Theme.px(340), Math.max(Theme.px(120), sheet.height - Theme.px(250))) : 0
        radius: 12
        color: Theme.dark ? Qt.rgba(0, 0, 0, 0.3) : Qt.rgba(0, 0, 0, 0.05)
        ListView {
            id: tree
            property bool follow: true
            anchors { fill: parent; margins: 10 }
            clip: true
            spacing: 3
            boundsBehavior: Flickable.StopAtBounds
            model: steps
            onMovementEnded: follow = atYEnd
            onContentHeightChanged: if (follow) Qt.callLater(positionViewAtEnd)
            delegate: Item {
                id: node
                required property string words
                required property bool output
                required property int status
                required property string elapsed
                required property int depth
                width: tree.width
                height: Math.max(Theme.px(16), text.implicitHeight)
                Mark { visible: node.status > 0; x: node.depth * 14; status: node.status }
                TextEdit {
                    id: text
                    x: node.depth * 14 + (node.status > 0 ? 6 + Theme.px(16) : 0)
                    width: parent.width - x - Theme.px(60)
                    readOnly: true
                    selectByMouse: true
                    wrapMode: Text.Wrap
                    text: node.words
                    textFormat: TextEdit.PlainText
                    color: node.output ? Theme.dim : Theme.text
                    selectionColor: Qt.alpha(Theme.accent, 0.5)
                    font.family: node.output ? "monospace" : Qt.application.font.family
                    font.pixelSize: Theme.px(node.output ? 11 : 12)
                    font.weight: node.depth === 0 ? Font.DemiBold : Font.Normal
                }
                Text { anchors.right: parent.right; text: node.elapsed; color: Theme.faint; font.pixelSize: Theme.px(11) }
            }
        }
    }
    Column {
        visible: sheet.running
        width: parent.width
        spacing: 6
        Text {
            width: parent.width
            elide: Text.ElideRight
            text: sheet.step
            textFormat: Text.PlainText
            color: Theme.dim
            font.pixelSize: Theme.px(12)
        }
        Rectangle {
            id: track
            width: parent.width
            height: 8
            radius: 4
            clip: true
            color: Theme.line
            Rectangle {
                id: fill
                visible: sheet.fraction >= 0
                height: 8
                radius: 4
                width: Math.max(8, track.width * Math.min(1, sheet.fraction))
                color: Theme.accent
            }
            Rectangle {
                visible: sheet.fraction < 0
                height: 8
                radius: 4
                width: track.width * 0.28
                color: Theme.accent
                SequentialAnimation on x {
                    running: sheet.running && sheet.fraction < 0 && sheet.open && Theme.pace > 0
                    loops: Animation.Infinite
                    NumberAnimation { from: 0; to: track.width * 0.72; duration: 900; easing.type: Easing.InOutSine }
                    NumberAnimation { from: track.width * 0.72; to: 0; duration: 900; easing.type: Easing.InOutSine }
                }
            }
        }
        Item {
            width: parent.width
            height: Theme.px(16)
            Text { width: parent.width - Theme.px(60); elide: Text.ElideRight; text: sheet.text; textFormat: Text.PlainText; color: Theme.dim; font.pixelSize: Theme.px(11) }
            Text { anchors.right: parent.right; visible: sheet.fraction >= 0; text: Math.round(Math.min(1, sheet.fraction) * 100) + "%"; color: Theme.text; font.pixelSize: Theme.px(11) }
        }
    }
    Text {
        visible: !sheet.running && sheet.saved.toString() !== ""
        width: parent.width
        elide: Text.ElideMiddle
        text: qsTr("Saved in %1").arg(decodeURIComponent(sheet.saved.toString().replace("file://", "")))
        textFormat: Text.PlainText
        color: Theme.dim
        font.pixelSize: Theme.px(12)
    }
    buttons: [
        PillButton { text: sheet.details ? qsTr("Less") : qsTr("Details"); onClicked: sheet.details = !sheet.details },
        PillButton {
            visible: !sheet.running
            text: sheet.saved.toString() ? qsTr("Open report") : qsTr("Save report")
            onClicked: {
                if (sheet.saved.toString())
                    Qt.openUrlExternally(sheet.saved);
                else if (!(sheet.saved = sheet.link.saveReport(sheet.result.report)).toString())
                    force.show({ kind: "error", title: qsTr("The report could not be saved") }, null);
            }
        },
        PillButton {
            visible: sheet.running
            danger: true
            enabled: sheet.cancelling !== 1
            text: sheet.cancelling === 0 ? qsTr("Cancel") : sheet.cancelling === 1 ? qsTr("Force (%1)").arg(sheet.countdown) : qsTr("Force")
            onClicked: sheet.cancel()
        },
        PillButton { visible: !sheet.running; primary: true; text: qsTr("Close"); onClicked: sheet.dismiss() }
    ]
    AskSheet { id: force; parent: sheet; z: 10 }
}
