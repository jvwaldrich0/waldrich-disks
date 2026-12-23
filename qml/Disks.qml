// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick

// How disks and file systems are named and coloured everywhere.
QtObject {
    readonly property var colors: ({
        "ext2": "#8fb4ff", "ext3": "#6f9dff", "ext4": "#4a86ff", "btrfs": "#ff9f43", "bcachefs": "#ff7a5c", "xfs": "#f2c230", "f2fs": "#ec6fb4",
        "fat16": "#7bd88f", "fat32": "#34c46e", "exfat": "#22b8a0", "ntfs": "#2fb6e6", "refs": "#58a8c8", "bitlocker": "#5a93b8",
        "swap": "#e2607a", "luks": "#9a77f5", "lvm": "#c08a5e", "extended": "#74b9d6", "hfs": "#b9a8ff", "hfs+": "#a792ff", "apfs": "#8d7bf0",
        "jfs": "#d6c04a", "nilfs2": "#c98bd8", "reiserfs": "#5fa8b5", "reiser4": "#4f8f9d", "udf": "#a9bd4f", "minix": "#b0a08a", "zfs": "#3f9fc0"
    })
    readonly property var glyphs: ({ "usb": "usb", "flash": "memory", "disk": "hard-drive-outline" })

    function color(fs) {
        return colors[fs] ?? "#8e8e98";
    }
    function empty(partition) {
        return partition.fs === "unallocated";
    }
    // 1,5 GiB. The engine counts in these units too.
    function size(bytes) {
        const units = ["B", "KiB", "MiB", "GiB", "TiB", "PiB"];
        let value = Number(bytes), unit = 0;
        for (; value >= 1024 && unit < units.length - 1; ++unit)
            value /= 1024;
        const digits = unit === 0 || value >= 100 ? 0 : value >= 10 ? 1 : 2;
        return value.toLocaleString(Qt.locale(), "f", digits) + " " + units[unit];
    }
    function number(value) {
        return Number(value).toLocaleString(Qt.locale(), "f", 0);
    }
    function percent(part, whole) {
        return whole > 0 ? Math.round(part * 100 / whole) + "%" : "";
    }
    function short(path) {
        return path.replace(/^\/dev\/(mapper\/)?/, "");
    }
    function title(partition) {
        return empty(partition) ? qsTr("Unallocated") : short(partition.path);
    }
    function table(name) {
        return ({ "gpt": "GPT", "msdos": "MBR", "loop": qsTr("no partition table"), "unrecognized": qsTr("no partition table") })[name] ?? name;
    }
    // All partitions of a disk, the logical ones after the one that they are in.
    function flat(device) {
        const all = [];
        for (const p of device?.partitions ?? [])
            all.push(p, ...(p.logicals ?? []));
        return all;
    }
    function same(a, b) {
        return a.length === b.length && a.every((x, i) => x === b[i]);
    }
    // The first line is what happened, with the rest below.
    function plain(text) {
        return String(text ?? "").replace(/<[^>]+>/g, "").trim();
    }
}
