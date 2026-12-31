// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// New, resize or move, and paste: where a partition starts and how big it is, by hand or by number.
Sheet {
    id: sheet
    required property var app
    required property Link link
    property string mode: "resize" // or create, paste
    property var part: null
    property var plan: null
    property string align: "mebibyte"
    property int type: 0
    property int system: 0
    readonly property var systems: plan?.systems ?? []
    readonly property var sizing: mode === "create" ? (type >= 0 && isExtended ? extendedSizing : systems[system] ?? null) : plan?.sizing ?? null
    readonly property var types: plan?.types ?? []
    readonly property bool isExtended: mode === "create" && types[type] === "extended"
    readonly property var extendedSizing: systems.find(s => s.fs === "extended") ?? systems[system]
    readonly property string fs: mode === "create" ? (isExtended ? "extended" : systems[system]?.fs ?? "") : mode === "paste" ? copiedFs : part?.fs ?? ""
    readonly property string copiedFs: {
        for (const device of link.devices)
            for (const p of Disks.flat(device))
                if (p.path === link.copied)
                    return p.fs;
        return "";
    }
    property real before: 0
    property real size: 0
    property real after: 0
    readonly property real total: sizing?.total ?? 1
    readonly property bool changed: mode !== "resize" || (sizing && (before !== sizing.before.value || size !== sizing.size.value || after !== sizing.after.value))
    cardWidth: Theme.px(580)
    glyph: mode === "create" ? "add" : mode === "paste" ? "content-paste" : "fit-width"
    title: mode === "create" ? qsTr("New partition") : mode === "paste" ? qsTr("Paste %1").arg(Disks.short(link.copied)) : qsTr("Resize or move %1").arg(part ? Disks.title(part) : "")
    subtitle: app.device ? Disks.short(app.device.path) + " · " + (mode === "resize" ? Disks.plain(part?.fsText) : qsTr("%1 unallocated").arg(Disks.size(part?.size ?? 0))) : ""
    first: sizeBox.input
    onAccepted: if (ok.enabled) save()

    function show(mode, part) {
        link.request("plan", app.device.path, part.index, { "for": mode }, reply => {
            if (reply.error)
                return;
            sheet.mode = mode;
            sheet.part = part;
            sheet.plan = reply;
            sheet.align = reply.align;
            sheet.type = 0;
            nameBox.text = labelBox.text = "";
            if (mode === "create")
                system = Math.max(0, reply.systems.findIndex(s => s.fs === "ext4" && s.allowed) >= 0 ? reply.systems.findIndex(s => s.fs === "ext4" && s.allowed) : reply.systems.findIndex(s => s.allowed));
            reset();
            open = true;
        });
    }
    function reset() {
        if (!sizing)
            return;
        before = sizing.before.value;
        size = sizing.size.value;
        after = sizing.after.value;
    }
    function save() {
        const data = { before: before, size: size, after: after, align: align };
        if (mode === "create")
            Object.assign(data, { fs: fs, type: types[type], name: nameBox.text, label: labelBox.enabled ? labelBox.text : "" });
        open = false;
        link.act(mode, app.device.path, part.index, data);
    }

    // The three always add up to the whole. Each function gives the first word to one of them.
    function clamp(value, low, high) {
        return Math.max(low, Math.min(high, Math.round(value)));
    }
    readonly property real lowBefore: sizing ? sizing.before.min : 0
    readonly property real lowAfter: sizing ? sizing.after.min : 0
    // the logical partitions stay inside of an extended one
    readonly property real highBefore: sizing ? (sizing.usedStart >= 0 && sizing.used > 0 ? Math.min(sizing.before.max, sizing.usedStart) : sizing.before.max) : 0
    readonly property real lowEnd: sizing && sizing.usedStart >= 0 && sizing.used > 0 ? sizing.usedStart + sizing.used : 0
    function place(b, s) {
        before = b;
        size = s;
        after = total - b - s;
    }
    function setBefore(value) {
        const b = clamp(value, lowBefore, highBefore);
        let s = Math.min(size, total - lowAfter - b);
        s = Math.max(s, sizing.size.min, lowEnd - b);
        place(Math.min(b, total - lowAfter - s), s);
    }
    function setSize(value) {
        const s = clamp(value, sizing.size.min, sizing.size.max);
        let b = Math.min(before, total - lowAfter - s);
        b = sizing.fixedStart ? before : Math.max(b, lowBefore);
        place(b, Math.max(Math.min(s, total - lowAfter - b), lowEnd - b));
    }
    function setAfter(value) {
        const a = clamp(value, lowAfter, sizing.after.max);
        if (sizing.fixedStart)
            return dragEnd(total - a);
        const b = total - a - size;
        if (b >= lowBefore && b <= highBefore)
            return place(b, size);
        const at = clamp(b, lowBefore, highBefore);
        place(at, clamp(total - a - at, Math.max(sizing.size.min, lowEnd - at), sizing.size.max));
    }
    function dragStart(value) { // the end stays
        const end = before + size;
        const b = clamp(value, Math.max(lowBefore, end - sizing.size.max), Math.min(highBefore, end - sizing.size.min));
        place(b, end - b);
    }
    function dragEnd(value) { // the start stays
        const s = clamp(value - before, Math.max(sizing.size.min, lowEnd - before), Math.min(sizing.size.max, total - lowAfter - before));
        place(before, s);
    }
    function move(value) {
        if (sizing.fixedStart)
            return;
        const b = clamp(value, Math.max(lowBefore, lowEnd - size), Math.min(highBefore, total - lowAfter - size));
        if (b + size <= total - lowAfter && b >= lowBefore)
            place(b, size);
    }

    Item { // the bar
        id: bar
        width: parent.width
        height: Theme.px(78)
        readonly property real perMib: width / sheet.total
        Rectangle {
            anchors.fill: parent
            radius: 14
            color: Theme.action
            border.color: Theme.line
        }
        Rectangle {
            id: body
            readonly property color tint: Disks.color(sheet.fs)
            readonly property real thin: Math.max(26, sheet.size * bar.perMib)
            x: Math.max(0, Math.min(bar.width - width, sheet.before * bar.perMib - (thin - sheet.size * bar.perMib) * sheet.before / Math.max(1, sheet.total - sheet.size)))
            width: Math.min(bar.width, thin)
            height: parent.height
            radius: 14
            color: Qt.alpha(tint, 0.36)
            border.width: 1.5
            border.color: tint
            Item {
                visible: sheet.mode !== "create" && (sheet.sizing?.used ?? 0) > 0
                clip: true
                x: sheet.sizing?.usedStart >= 0 ? Math.max(0, (sheet.sizing.usedStart - sheet.before) * bar.perMib) : 0
                width: Math.min(body.width - x, (sheet.sizing?.used ?? 0) * bar.perMib)
                height: parent.height
                Rectangle { x: -parent.x; width: body.width; height: parent.height; radius: 14; color: Qt.alpha(body.tint, 0.55) }
            }
            Text {
                anchors.centerIn: parent
                visible: body.width > implicitWidth + 40
                text: Disks.size(sheet.size * 1048576)
                color: Theme.text
                font.pixelSize: Theme.px(15)
                font.weight: Font.DemiBold
            }
            MouseArea {
                id: grab
                anchors.fill: parent
                property real from
                property real start
                enabled: !!sheet.sizing && !sheet.sizing.fixedStart
                cursorShape: enabled ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor) : Qt.ArrowCursor
                onPressed: mouse => { from = mapToItem(bar, mouse.x, 0).x; start = sheet.before; }
                onPositionChanged: mouse => { if (pressed) sheet.move(start + (mapToItem(bar, mouse.x, 0).x - from) / bar.perMib); }
            }
            component Handle: Item {
                id: handle
                property bool atStart
                width: 13
                height: parent.height
                x: atStart ? 0 : parent.width - width
                visible: !!sheet.sizing && !(atStart && sheet.sizing.fixedStart) && sheet.sizing.size.min < sheet.sizing.size.max
                Rectangle { anchors.centerIn: parent; width: 4; height: Theme.px(26); radius: 2; color: pull.containsMouse || pull.pressed ? "#ffffff" : Qt.rgba(1, 1, 1, 0.75) }
                MouseArea {
                    id: pull
                    anchors.fill: parent
                    anchors.margins: -2
                    hoverEnabled: true
                    property real from
                    property real start
                    cursorShape: Qt.SizeHorCursor
                    onPressed: mouse => { from = mapToItem(bar, mouse.x, 0).x; start = handle.atStart ? sheet.before : sheet.before + sheet.size; }
                    onPositionChanged: mouse => {
                        if (!pressed)
                            return;
                        const to = start + (mapToItem(bar, mouse.x, 0).x - from) / bar.perMib;
                        handle.atStart ? sheet.dragStart(to) : sheet.dragEnd(to);
                    }
                }
            }
            Handle { atStart: true }
            Handle { atStart: false }
        }
    }
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        text: !sheet.sizing ? "" : (sheet.sizing.size.min === sheet.sizing.size.max ? qsTr("The size can't change here")
            : qsTr("From %1 to %2").arg(Disks.size(sheet.sizing.size.min * 1048576)).arg(Disks.size(sheet.sizing.size.max * 1048576)))
            + (sheet.sizing.fixedStart && sheet.mode === "resize" ? " · " + qsTr("the start can't move") : "")
        color: Theme.dim
        font.pixelSize: Theme.px(11)
    }

    component MibBox: TextBox {
        id: mib
        property real value
        property bool typing: false
        signal chosen(real value)
        width: parent.width > Theme.px(440) ? (parent.width - 20) / 3 : parent.width
        implicitHeight: Theme.px(54)
        numeric: true
        unit: "MiB"
        function show() { if (!input.activeFocus || !typing) text = String(value); }
        function commit() {
            if (typing && text !== "")
                chosen(Number(text));
            typing = false;
            text = String(value);
        }
        onValueChanged: show()
        Component.onCompleted: show()
        onEdited: typing = true
        input.onActiveFocusChanged: if (!input.activeFocus) commit()
        input.onEditingFinished: commit()
        input.Keys.onUpPressed: { commit(); chosen(value + 1); }
        input.Keys.onDownPressed: { commit(); chosen(value - 1); }
        onAccepted: if (ok.enabled) sheet.save()
    }
    Flow {
        width: parent.width
        spacing: 10
        MibBox { label: qsTr("Before"); value: sheet.before; enabled: !!sheet.sizing && !sheet.sizing.fixedStart; onChosen: v => sheet.setBefore(v) }
        MibBox { id: sizeBox; label: qsTr("Size"); value: sheet.size; onChosen: v => sheet.setSize(v) }
        MibBox { label: qsTr("After"); value: sheet.after; onChosen: v => sheet.setAfter(v) }
    }
    Flow {
        visible: sheet.mode === "create"
        width: parent.width
        spacing: 10
        readonly property real cell: (width - 10) / 2
        SelectBox {
            width: parent.cell
            label: qsTr("File system")
            picker: sheet.app.picker
            enabled: !sheet.isExtended
            items: sheet.isExtended ? [{ name: "extended", color: Disks.color("extended") }]
                : sheet.systems.map(s => ({ name: s.name, color: Disks.color(s.fs), off: !s.allowed }))
            current: sheet.isExtended ? 0 : sheet.system
            onPicked: i => { sheet.system = i; sheet.keep(); }
        }
        SelectBox {
            width: parent.cell
            label: qsTr("Create as")
            picker: sheet.app.picker
            visible: sheet.types.length > 1
            items: sheet.types.map(t => ({ name: ({ primary: qsTr("Primary"), logical: qsTr("Logical"), extended: qsTr("Extended") })[t] }))
            current: sheet.type
            onPicked: i => { sheet.type = i; sheet.keep(); }
        }
        TextBox {
            id: labelBox
            width: parent.cell
            label: qsTr("Label")
            enabled: !sheet.isExtended && (sheet.systems[sheet.system]?.labelLength ?? 0) > 0
            input.maximumLength: Math.max(1, sheet.systems[sheet.system]?.labelLength ?? 1)
            onAccepted: if (ok.enabled) sheet.save()
        }
        TextBox {
            id: nameBox
            width: sheet.types.length > 1 ? parent.cell : parent.width
            visible: (sheet.plan?.nameLength ?? 0) > 0
            label: qsTr("Partition name")
            input.maximumLength: Math.max(1, sheet.plan?.nameLength ?? 1)
            onAccepted: if (ok.enabled) sheet.save()
        }
    }
    // with another file system the limits are others
    function keep() {
        const wasFull = after <= lowAfter;
        if (!sizing)
            return;
        wasFull || size > sizing.size.max || size < sizing.size.min ? reset() : setSize(size);
    }
    Row {
        spacing: 10
        Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Align to"); color: Theme.dim; font.pixelSize: Theme.px(12) }
        Chips {
            options: [{ value: "mebibyte", label: "MiB" }, { value: "cylinder", label: qsTr("Cylinder") }, { value: "none", label: qsTr("None") }]
            value: sheet.align
            onPicked: v => sheet.align = v
        }
    }
    buttons: [
        PillButton { text: qsTr("Cancel"); onClicked: sheet.dismiss() },
        PillButton {
            id: ok
            primary: true
            enabled: sheet.changed
            text: sheet.mode === "create" ? qsTr("Add") : sheet.mode === "paste" ? qsTr("Paste") : qsTr("Resize or move")
            onClicked: sheet.save()
        }
    ]
}
