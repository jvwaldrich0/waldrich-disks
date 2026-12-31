// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Window

Window {
    id: window
    readonly property bool filled: visibility === Window.Maximized || visibility === Window.FullScreen
    readonly property int sideWidth: Math.min(Theme.px(214), width * 0.3)
    readonly property int panelWidth: inspect && width >= Theme.px(960) ? Theme.px(252) : 0
    property bool inspect: true
    property bool leaving: false

    // What is chosen. After each change of the disks it is looked for again.
    property var device: null
    property var partition: null
    readonly property alias picker: picker
    readonly property bool idle: link.state === Link.Ready && !link.busy && !link.applying
    readonly property bool sheetOpen: [sizes, names, flagSheet, tables, support, about, work, ask, picker].some(s => s.open)

    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    title: Qt.application.displayName
    width: 1120
    height: 700
    minimumWidth: Math.max(780, Math.min(Theme.px(780), Screen.desktopAvailableWidth * 0.9))
    minimumHeight: Math.max(520, Math.min(Theme.px(520), Screen.desktopAvailableHeight * 0.9))
    visible: true

    function choose(path) {
        if (device?.path === path)
            return;
        device = link.devices.find(d => d.path === path) ?? link.devices[0] ?? null;
        partition = largest();
    }
    function largest() {
        const parts = Disks.flat(device).filter(p => p.type !== "extended");
        return parts.length ? parts.reduce((a, b) => b.size > a.size ? b : a) : null;
    }
    function pick(part) {
        partition = part;
    }
    function follow() {
        const old = partition, before = Disks.flat(device).map(p => p.path);
        device = link.devices.find(d => d.path === device?.path) ?? link.devices[0] ?? null;
        const parts = Disks.flat(device);
        const born = old && Disks.empty(old) ? parts.find(p => p.fresh && !before.includes(p.path)) : undefined; // out of the space that was chosen
        partition = born ?? (old && !Disks.empty(old) ? parts.find(p => p.path === old.path) : undefined) ?? (old ? parts.find(p => Disks.same(p.index, old.index)) : undefined) ?? largest();
    }
    function step(by) {
        const parts = Disks.flat(device);
        const at = parts.findIndex(p => partition && Disks.same(p.index, partition.index));
        if (parts.length)
            partition = parts[Math.max(0, Math.min(parts.length - 1, at + by))];
    }

    // ---- what can be done with the partition ----
    readonly property bool blank: device !== null && (device.table === "unrecognized" || device.table === "")
    readonly property var actions: {
        const p = partition;
        if (!p)
            return [];
        const can = name => idle && p.can.includes(name);
        const empty = Disks.empty(p), extended = p.type === "extended";
        const list = [];
        const add = (id, name, glyph, run, more) => list.push(Object.assign({ id: id, name: name, glyph: glyph, run: run, off: !can(id) }, more));
        if (blank && empty)
            add("table", qsTr("New partition table"), "table-rows", () => tables.show(), { short: qsTr("New table"), pill: true, off: !idle || device.readonly });
        add("new", qsTr("New…"), "add", () => sizes.show("create", p), { short: qsTr("New"), pill: empty && !blank, key: "Insert" });
        add("resize", qsTr("Resize or move…"), "fit-width", () => sizes.show("resize", p), { short: qsTr("Resize"), pill: !empty });
        add("format", qsTr("Format to…"), "ink-eraser", at => formats(p, at), { short: qsTr("Format"), pill: !empty && !extended });
        add("copy", qsTr("Copy"), "content-copy", () => act("copy"), { pill: !empty && !extended, key: "Ctrl+C" });
        add("paste", qsTr("Paste"), "content-paste", () => empty ? sizes.show("paste", p) : act("paste"), { pill: link.copied !== "" && can("paste") || empty && !blank, key: "Ctrl+V" });
        if (p.encrypted || p.can.includes("crypt"))
            add("crypt", p.cryptText || qsTr("Open encryption"), p.open ? "lock" : "lock-open", () => act("crypt"), { short: p.open ? qsTr("Close") : qsTr("Open"), pill: true });
        if (p.can.includes("mount"))
            add("mount", p.mountpoints.length > 1 ? qsTr("Mount on…") : qsTr("Mount on %1").arg(p.mountpoints[0]), "play-arrow", at => mount(p, at), { short: qsTr("Mount"), pill: true });
        else if (p.can.includes("busy") && p.busyText)
            add("busy", p.busyText.replace(/_/g, ""), p.busy ? "eject" : "play-arrow", () => act("busy"), { pill: true });
        add("name", qsTr("Partition name…"), "edit", () => names.show(qsTr("Name of %1").arg(Disks.title(p)), qsTr("Kept in the partition table"), qsTr("Name"), p.name, device.nameLength, text => act("name", { value: text })), { line: true });
        add("label", qsTr("File system label…"), "label", () => names.show(qsTr("Label of %1").arg(Disks.title(p)), p.fsText, qsTr("Label"), p.label, p.labelLength, text => act("label", { value: text })));
        add("uuid", qsTr("New UUID"), "fingerprint", () => act("uuid"));
        add("flags", qsTr("Flags…"), "flag", () => flagSheet.show(p));
        add("check", qsTr("Check and repair"), "build", () => act("check"));
        add("delete", qsTr("Delete"), "delete", () => act("delete"), { pill: !empty, danger: true, line: true, key: "Delete" });
        if (!empty)
            list.push({ id: "more", name: qsTr("More"), glyph: "more-horiz", run: at => partitionMenu(at), pill: true });
        return list;
    }
    function act(verb, data) {
        link.act(verb, device.path, partition.index, data ?? {});
    }
    function run(id) {
        const action = actions.find(a => a.id === id);
        if (action && !action.off && !sheetOpen)
            action.run();
    }
    function main() { // double click
        run(Disks.empty(partition) ? (blank ? "table" : "new") : "resize");
    }
    function partitionMenu(at) {
        const list = actions.filter(a => a.id !== "more" && (Disks.empty(partition) ? a.pill : true));
        picker.show(list.map(a => ({ name: a.name, glyph: a.glyph, off: a.off, danger: a.danger, line: a.line, symbol: a.key ?? "" })), -1, i => list[i].run(at), at, "");
    }
    function diskMenu(at) {
        picker.show([
            { name: qsTr("New partition table…"), glyph: "table-rows", off: !idle || device.readonly },
            { name: qsTr("Read the disks again"), glyph: "refresh", off: !idle, symbol: "Ctrl+R" }], -1, i => i === 0 ? tables.show() : refresh(), at, "");
    }
    function formats(part, at) {
        const all = link.systems.filter(s => s.fs !== "luks" && s.fs !== "cleared").map(s => ({ fs: s.fs, name: s.name, off: !s.create, color: Disks.color(s.fs) }));
        const list = [...all.filter(s => !s.off), ...all.filter(s => s.off)];
        list.push({ fs: "cleared", name: qsTr("Cleared, without a file system"), glyph: "ink-eraser", line: true });
        picker.show(list, -1, i => link.act("format", device.path, part.index, { fs: list[i].fs }), at, qsTr("Format %1 to").arg(Disks.title(part)));
    }
    function mount(part, at) {
        const go = i => link.act("mount", device.path, part.index, { point: i });
        if (part.mountpoints.length < 2)
            return go(0);
        picker.show(part.mountpoints.map(m => ({ name: m, glyph: "play-arrow" })), -1, go, at, qsTr("Mount on"));
    }
    function refresh() { if (idle) link.send("refresh"); }
    function undo() { if (idle && link.operations.length) link.send("undo"); }
    function clear() { if (idle && link.operations.length) link.send("clear"); }
    function apply() {
        if (!idle || !link.operations.length || sheetOpen)
            return;
        const count = link.operations.length;
        ask.show({ kind: "warning", title: count === 1 ? qsTr("Apply the pending operation?") : qsTr("Apply the %1 pending operations?").arg(count),
            text: qsTr("Changing partitions can cause loss of data. Keep a copy of what matters before you go on."),
            buttons: [{ id: "", label: qsTr("Cancel"), primary: false }, { id: "go", label: qsTr("Apply"), primary: true }] },
            answer => { if (answer === "go") link.send("apply"); });
    }
    function showSupport() { support.open = true; }
    function showAbout() { about.open = true; }

    onClosing: close => {
        if (link.applying) {
            close.accepted = false;
        } else if (link.operations.length && !leaving) {
            close.accepted = false;
            if (!ask.open)
                ask.show({ kind: "warning", title: qsTr("Quit without applying?"),
                    text: link.operations.length === 1 ? qsTr("1 operation is pending and will be forgotten.") : qsTr("%1 operations are pending and will be forgotten.").arg(link.operations.length),
                    buttons: [{ id: "quit", label: qsTr("Quit"), danger: true, primary: false }, { id: "", label: qsTr("Stay"), primary: true }] },
                    answer => { if (answer === "quit") { leaving = true; window.close(); } });
        }
    }

    Link {
        id: link
        onDisksChanged: window.follow()
        onAsked: question => ask.show(question, answer => link.send("answer", { id: question.id, value: answer }))
    }
    Frame { id: frame; window: window; radius: 12 }
    Component.onCompleted: link.start()

    Shortcut { sequences: ["Ctrl+R", StandardKey.Refresh]; onActivated: if (!window.sheetOpen) window.refresh() }
    Shortcut { sequences: [StandardKey.Undo]; enabled: !window.sheetOpen; onActivated: window.undo() }
    Shortcut { sequences: ["Ctrl+Return", "Ctrl+Enter"]; enabled: !window.sheetOpen; onActivated: window.apply() }
    Shortcut { sequence: "Insert"; enabled: !window.sheetOpen; onActivated: window.run("new") }
    Shortcut { sequence: "Delete"; enabled: !window.sheetOpen; onActivated: window.run("delete") }
    Shortcut { sequences: [StandardKey.Copy]; enabled: !window.sheetOpen && !window.activeFocusItem?.selectedText; onActivated: window.run("copy") }
    Shortcut { sequences: [StandardKey.Paste]; enabled: !window.sheetOpen; onActivated: window.run("paste") }
    Shortcut { sequence: "Up"; enabled: !window.sheetOpen; onActivated: window.step(-1) }
    Shortcut { sequence: "Down"; enabled: !window.sheetOpen; onActivated: window.step(1) }
    Shortcut { sequence: "Return"; enabled: !window.sheetOpen && window.partition !== null; onActivated: window.main() }
    Shortcut { sequence: "Ctrl+I"; onActivated: window.inspect = !window.inspect }
    Shortcut { sequences: [StandardKey.Quit, StandardKey.Close]; onActivated: window.close() }

    // The keyboard comes back here, as a hidden field would keep the shortcuts for itself
    Item { id: home; focus: true }
    onSheetOpenChanged: if (!sheetOpen) home.forceActiveFocus()

    Rectangle {
        anchors.fill: parent
        radius: window.filled ? 0 : 12
        color: Theme.glass(frame.blur)
        border.width: window.filled ? 0 : 1
        border.color: Theme.dark ? Qt.rgba(1, 1, 1, 0.13) : Qt.rgba(0, 0, 0, 0.1)
    }
    Rectangle {
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom; margins: window.filled ? 0 : 1 }
        width: window.sideWidth - 1
        topLeftRadius: window.filled ? 0 : 11
        bottomLeftRadius: topLeftRadius
        color: Theme.sideGlass()
        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.line }
    }
    Rectangle {
        visible: window.panelWidth > 0 && link.state === Link.Ready
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom; margins: window.filled ? 0 : 1 }
        width: window.panelWidth - 1
        topRightRadius: window.filled ? 0 : 11
        bottomRightRadius: topRightRadius
        color: Theme.sideGlass()
        Rectangle { width: 1; height: parent.height; color: Theme.line }
    }
    MouseArea { // any empty spot moves the window
        anchors.fill: parent
        property point from
        onPressed: mouse => from = Qt.point(mouse.x, mouse.y)
        onPositionChanged: mouse => {
            if (pressed && Math.hypot(mouse.x - from.x, mouse.y - from.y) > 5)
                window.startSystemMove();
        }
        onDoubleClicked: mouse => {
            if (mouse.y < 18 + Theme.px(30))
                window.filled ? window.showNormal() : window.showMaximized();
        }
    }
    Sidebar { width: window.sideWidth; height: parent.height; app: window; link: link }
    Inspector {
        visible: window.panelWidth > 0 && link.state === Link.Ready
        x: parent.width - width
        width: window.panelWidth
        height: parent.height
        app: window
    }

    Item {
        id: main
        visible: link.state === Link.Ready
        anchors { fill: parent; leftMargin: window.sideWidth + 18; rightMargin: window.panelWidth + 18; topMargin: 14; bottomMargin: 14 }

        Column {
            width: tools.x - 10
            spacing: 1
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: window.device ? window.device.model || Disks.short(window.device.path) : qsTr("No disks found")
                textFormat: Text.PlainText
                color: Theme.text
                font.pixelSize: Theme.px(19)
                font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: window.device ? [window.device.path, Disks.size(window.device.size), Disks.table(window.device.table), window.device.readonly ? qsTr("read only") : ""].filter(t => t).join(" · ") : ""
                textFormat: Text.PlainText
                color: Theme.dim
                font.pixelSize: Theme.px(12)
            }
        }
        Row {
            id: tools
            anchors.right: parent.right
            y: 4
            spacing: 2
            GlyphButton { glyph: "refresh"; label: qsTr("Read the disks again"); spinning: link.busy; enabled: link.busy || window.idle; onClicked: window.refresh() }
            GlyphButton { glyph: "table-rows"; label: qsTr("New partition table"); enabled: window.idle && window.device !== null && !window.device.readonly; onClicked: tables.show() }
            GlyphButton { glyph: "info"; label: qsTr("Information"); active: window.panelWidth > 0; enabled: window.width >= Theme.px(960); onClicked: window.inspect = !window.inspect }
        }
        DiskMap {
            id: map
            visible: window.device !== null
            y: 18 + Theme.px(40)
            width: parent.width
            app: window
            device: window.device
        }
        PartitionList {
            visible: window.device !== null
            anchors { left: parent.left; right: parent.right; top: map.bottom; topMargin: 20; bottom: pill.top; bottomMargin: 10 }
            app: window
        }
        Actions {
            id: pill
            visible: shown.length > 0
            anchors { horizontalCenter: parent.horizontalCenter; bottom: pending.top; bottomMargin: pending.visible ? 12 : 0 }
            app: window
        }
        Pending {
            id: pending
            most: main.height - map.y - map.height - pill.height - 64 - Theme.px(32) - Theme.px(60) // so that a partition is still seen
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            app: window
            link: link
        }
    }

    Column { // while there are no disks to show, and why
        visible: link.state !== Link.Ready
        x: window.sideWidth + (window.width - window.sideWidth - width) / 2
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(Theme.px(380), window.width - window.sideWidth - 40)
        spacing: 12
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Theme.px(64)
            height: width
            radius: 22
            color: Qt.alpha(link.state === Link.Waiting ? Theme.accent : Theme.warning, 0.18)
            Glyph {
                anchors.centerIn: parent
                size: Theme.px(32)
                name: link.state === Link.Waiting ? "hard-drive-outline" : link.state === Link.Refused ? "lock" : "warning"
                color: link.state === Link.Waiting ? Theme.accent : Theme.warning
            }
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: ({ [Link.Waiting]: link.hello.event ? qsTr("Reading the disks") : qsTr("Waiting for your password"), [Link.Missing]: qsTr("The engine is not installed"),
                [Link.Refused]: qsTr("Not authorized"), [Link.Gone]: qsTr("The engine stopped") })[link.state] ?? ""
            color: Theme.text
            font.pixelSize: Theme.px(18)
            font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: ({ [Link.Waiting]: link.hello.event ? link.busyText : qsTr("Only the administrator can read and change disks."),
                [Link.Missing]: qsTr("Run install.sh of Disks. It should be in %1.").arg(link.failure),
                [Link.Refused]: qsTr("Disks can't be read without the password of the administrator."),
                [Link.Gone]: link.failure })[link.state] ?? ""
            textFormat: Text.PlainText
            color: Theme.dim
            font.pixelSize: Theme.px(13)
            maximumLineCount: 10
            elide: Text.ElideRight
        }
        PillButton {
            visible: link.state !== Link.Waiting
            anchors.horizontalCenter: parent.horizontalCenter
            primary: true
            text: qsTr("Try again")
            onClicked: link.start()
        }
    }

    // Under the disks nothing works while the engine reads them
    MouseArea {
        visible: link.busy && link.state === Link.Ready && !window.sheetOpen
        anchors { fill: main; topMargin: 10 + Theme.px(40) }
        hoverEnabled: true
        cursorShape: Qt.BusyCursor
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = false
        Rectangle {
            visible: busyText.text !== ""
            anchors.horizontalCenter: parent.horizontalCenter
            y: pill.y - parent.anchors.topMargin - height - 10
            width: busyText.implicitWidth + 28
            height: Theme.px(30)
            radius: height / 2
            color: Theme.dark ? "#0b0b0d" : "#1d1d20"
            Text { id: busyText; anchors.centerIn: parent; text: Disks.plain(link.busyText); color: "#f5f5f7"; font.pixelSize: Theme.px(12) }
        }
    }
    WindowButtons { x: 18; y: 2.5 + Theme.px(15); window: window }

    SupportSheet { id: support; link: link }
    AboutSheet { id: about; link: link }
    SizeSheet { id: sizes; app: window; link: link }
    TextSheet { id: names }
    FlagsSheet { id: flagSheet; app: window; link: link }
    TableSheet { id: tables; app: window; link: link }
    ApplySheet { id: work; app: window; link: link }
    AskSheet { id: ask; z: 40 }
    Picker { id: picker }

    Repeater { // the edges resize the window
        model: window.filled ? [] : [Qt.TopEdge, Qt.BottomEdge, Qt.LeftEdge, Qt.RightEdge, Qt.TopEdge | Qt.LeftEdge, Qt.TopEdge | Qt.RightEdge, Qt.BottomEdge | Qt.LeftEdge, Qt.BottomEdge | Qt.RightEdge]
        MouseArea {
            required property int modelData
            readonly property bool atLeft: modelData & Qt.LeftEdge
            readonly property bool atRight: modelData & Qt.RightEdge
            readonly property bool atTop: modelData & Qt.TopEdge
            readonly property bool atBottom: modelData & Qt.BottomEdge
            readonly property bool corner: (atLeft || atRight) && (atTop || atBottom)
            readonly property int thick: corner ? 10 : 5
            x: atRight ? window.width - thick : atLeft ? 0 : 10
            y: atBottom ? window.height - thick : atTop ? 0 : 10
            width: atLeft || atRight ? thick : window.width - 20
            height: atTop || atBottom ? thick : window.height - 20
            cursorShape: !corner ? (atLeft || atRight ? Qt.SizeHorCursor : Qt.SizeVerCursor) : atLeft === atTop ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
            onPressed: window.startSystemResize(modelData)
        }
    }
}
