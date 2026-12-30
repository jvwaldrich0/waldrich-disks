# SPDX-License-Identifier: GPL-3.0-or-later
"""Plans operations on images of disks. Needs no root, and nothing is applied to a real disk."""
import os
import subprocess
import sys
import tempfile
import unittest

from engine import Engine

ENGINE = os.environ.get("ENGINE", "build/engine/waldrich-disks-engine-bin")
MIB = 1048576


class Plan(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()

    def tearDown(self):
        if hasattr(self, "engine"):
            self.assertEqual(self.engine.close(), 0)
            self.engine.process.stdout.close()
        self.folder.cleanup()

    def open(self, *script, size=512):
        self.disk = os.path.join(self.folder.name, "disk.img")
        with open(self.disk, "wb") as file:
            file.truncate(size * MIB)
        if script:
            subprocess.run(["parted", "-s", self.disk, *script], check=True)
        self.engine = Engine([ENGINE, self.disk])
        return self.engine, self.disk

    def paths(self):
        return [p["path"].replace(self.disk, "") for p in self.engine.partitions(self.disk)]

    def test_empty_disk_has_no_table(self):
        e, disk = self.open()
        whole = e.partitions(disk)[0]
        self.assertEqual((whole["type"], whole["fs"], whole["can"]), ("unpartitioned", "unallocated", ["new"]))
        self.assertNotIn("systems", e.plan("create", disk, whole))
        self.assertIn("No partition table", e.asked[0]["title"])
        self.assertEqual(e.ask("tables", disk)["preferred"], "msdos")
        e.do("tables", disk, type="gpt")
        self.assertEqual(e.device(disk)["table"], "gpt")
        self.assertEqual(self.paths(), ["unallocated"])

    def test_create_is_aligned_and_undone(self):
        e, disk = self.open("mklabel", "gpt")
        space = e.partition(disk, "unallocated")
        self.assertEqual(space["can"], ["new"])
        e.create(disk, space, "ext4", 100, name="System", label="root")
        new = e.partition(disk, "New Partition #1")
        self.assertEqual((new["start"], new["size"], new["name"], new["label"], new["fresh"]), (2048, 100 * MIB, "System", "root", True))
        self.assertEqual(len(e.state["operations"]), 1)
        e.create(disk, e.partition(disk, "unallocated"), "swap", 50)
        self.assertEqual(e.partition(disk, "New Partition #2")["start"], 2048 + 100 * 2048)
        e.do("undo")
        self.assertEqual(self.paths(), ["New Partition #1", "unallocated"])
        e.do("clear")
        self.assertEqual((self.paths(), e.state["operations"]), (["unallocated"], []))

    def test_whole_disk_leaves_room_for_the_backup_table(self):
        e, disk = self.open("mklabel", "gpt")
        e.create(disk, e.partition(disk, "unallocated"), "ext4")
        new = e.partition(disk, "New Partition #1")
        self.assertLessEqual(new["end"], 512 * 2048 - 34)

    def test_deleting_a_new_partition_forgets_it(self):
        e, disk = self.open("mklabel", "gpt")
        e.create(disk, e.partition(disk, "unallocated"), "ext4", 100)
        e.create(disk, e.partition(disk, "unallocated"), "ext4", 100)
        e.do("delete", disk, e.partition(disk, "New Partition #1"))
        self.assertEqual(self.paths(), ["unallocated", "New Partition #2", "unallocated"])
        self.assertEqual(len(e.state["operations"]), 1)

    def test_resize_of_a_new_partition_is_merged(self):
        e, disk = self.open("mklabel", "gpt")
        e.create(disk, e.partition(disk, "unallocated"), "ext4", 100)
        new = e.partition(disk, "New Partition #1")
        sizing = e.plan("resize", disk, new)["sizing"]
        self.assertFalse(sizing["fixedStart"])
        e.do("resize", disk, new, before=51, size=200, after=sizing["total"] - 251)
        new = e.partition(disk, "New Partition #1")
        self.assertEqual((new["start"], new["size"]), (52 * 2048, 200 * MIB))
        self.assertEqual(len(e.state["operations"]), 1)

    def test_sizes_outside_of_the_limits_are_refused(self):
        e, disk = self.open("mklabel", "gpt")
        space = e.partition(disk, "unallocated")
        for before, size, after in ((1, 600, 0), (0, 511, 0), (1, 100, 0), (1, -5, 515), (400, 200, -88)):
            e.do("create", disk, space, wait="ask", fs="ext4", type="primary", before=before, size=size, after=after)
            self.assertEqual(e.state["operations"], [])

    def test_a_command_about_an_older_state_is_refused(self):
        e, disk = self.open("mklabel", "gpt", "mkpart", "a", "ext4", "1MiB", "100MiB", "mkpart", "b", "ext4", "100MiB", "200MiB")
        first = e.partition(disk, disk + "1")
        old = e.state["revision"]
        e.do("delete", disk, first)
        e.send("delete", device=disk, partition=[1], revision=old, seq=99)
        self.assertEqual(e.until("reply", seq=99)["error"], "stale")
        e.until("state")
        self.assertEqual(len(e.state["operations"]), 1)

    def test_what_is_not_offered_is_refused(self):
        e, disk = self.open("mklabel", "gpt", "mkpart", "a", "ext4", "1MiB", "100MiB")
        self.assertEqual(e.ask("format", disk, e.partition(disk, "unallocated"), fs="ext4")["error"], "refused")
        self.assertEqual(e.ask("paste", disk, e.partition(disk, "unallocated"), before=1, size=1, after=1)["error"], "refused")
        self.assertEqual(e.state["operations"], [])

    def test_msdos_types(self):
        e, disk = self.open("mklabel", "msdos")
        self.assertEqual(e.plan("create", disk, e.partition(disk, "unallocated"))["types"], ["primary", "extended"])
        e.create(disk, e.partition(disk, "unallocated"), "extended", type="extended")
        self.assertEqual(self.paths(), ["New Partition #1", "unallocated"])
        inside = e.partition(disk, "unallocated")
        self.assertEqual(inside["index"], [0, 0])
        self.assertEqual(e.plan("create", disk, inside)["types"], ["logical"])
        e.create(disk, inside, "ext4", 100, type="logical")
        logical = e.partition(disk, "New Partition #2")
        self.assertEqual((logical["type"], logical["index"], logical["start"]), ("logical", [0, 0], 4096))

    def test_four_primaries_are_the_most(self):
        e, disk = self.open("mklabel", "msdos")
        for _ in range(4):
            e.create(disk, e.partition(disk, "unallocated"), "ext4", 100)
        self.assertNotIn("systems", e.plan("create", disk, e.partition(disk, "unallocated")))
        self.assertIn("more than 4 primary", e.asked[-1]["title"])

    def test_format_has_limits(self):
        e, disk = self.open("mklabel", "gpt", "mkpart", "a", "ext4", "1MiB", "20MiB")
        e.do("format", disk, e.partition(disk, disk + "1"), wait="ask", fs="fat32")
        self.assertIn("requires a partition of at least", e.asked[-1]["text"])
        e.do("format", disk, e.partition(disk, disk + "1"), fs="ext4")
        self.assertEqual(e.partition(disk, disk + "1")["fs"], "ext4")

    def test_flags_change_at_once_but_not_with_operations_waiting(self):
        e, disk = self.open("mklabel", "gpt", "mkpart", "a", "fat32", "1MiB", "100MiB", "mkpart", "b", "ext4", "100MiB", "200MiB")
        first = e.partition(disk, disk + "1")
        flags = {f["name"]: f["on"] for f in e.ask("flags", disk, first)["flags"]}
        self.assertFalse(flags["esp"])
        flags = {f["name"]: f["on"] for f in e.ask("flags", disk, first, flag="esp", state=True)["flags"]}
        self.assertTrue(flags["esp"])
        e.do("refresh")
        self.assertIn("esp", e.partition(disk, disk + "1")["flags"])
        e.do("name", disk, e.partition(disk, disk + "2"), value="Data")
        self.assertNotIn("flags", e.ask("flags", disk, e.partition(disk, disk + "1")))

    def test_names_are_cut_to_what_the_table_takes(self):
        e, disk = self.open("mklabel", "gpt", "mkpart", "a", "ext4", "1MiB", "100MiB")
        e.do("name", disk, e.partition(disk, disk + "1"), value="x" * 50)
        self.assertEqual(e.partition(disk, disk + "1")["name"], "x" * 36)

    def test_no_new_table_over_waiting_operations(self):
        e, disk = self.open("mklabel", "gpt")
        e.create(disk, e.partition(disk, "unallocated"), "ext4", 100)
        self.assertNotIn("types", e.ask("tables", disk))
        self.assertIn("pending", e.asked[-1]["title"])

    def test_nonsense_is_ignored(self):
        e, disk = self.open("mklabel", "gpt")
        e.process.stdin.write(b"\n{\n[]\n{\"do\":5}\n\xff\xfe\n")
        for bad in ([], [9], [-1], [0, 0], ["x"], "x"):
            e.send("delete", device=disk, partition=bad, revision=e.state["revision"], seq=1)
            self.assertIn("error", e.until("reply"))
            e.until("state") if bad != [0] else None
        e.do("refresh")
        self.assertEqual(self.paths(), ["unallocated"])

    def test_without_root_only_images(self):
        self.open("mklabel", "gpt")
        if os.getuid():
            self.assertEqual(subprocess.run([ENGINE], stdin=subprocess.DEVNULL, capture_output=True).returncode, 1)
            self.assertEqual(subprocess.run([ENGINE, "/dev/null"], stdin=subprocess.DEVNULL, capture_output=True).returncode, 1)


if __name__ == "__main__":
    unittest.main()
