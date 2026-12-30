# SPDX-License-Identifier: GPL-3.0-or-later
"""Applies operations to disks and checks what is on them, with files inside. It ERASES DISKS, so it only runs against
a virtual machine: ENGINE and SHELL are commands that reach the engine and a root shell in there (see tests/README.md)."""
import os
import shlex
import subprocess
import time
import unittest

from engine import Engine

MIB = 1048576
ENGINE = shlex.split(os.environ.get("ENGINE", ""))
SHELL = shlex.split(os.environ.get("SHELL_COMMAND", ""))
FAST = {"nvme": "/dev/nvme0n1", "scsi": "/dev/sda", "scsi2": "/dev/sdb"}


def sh(command, check=True):
    """Runs as root in the machine."""
    result = subprocess.run(SHELL, input=f"( {command}\n) 2>&1; echo; echo STATUS=$?".replace("; echo; echo STATUS=$?", "; s=$?; echo; echo STATUS=$s"),
                            capture_output=True, text=True, timeout=50)
    output, _, status = result.stdout.rpartition("STATUS=")
    if check and status.strip() != "0":
        raise AssertionError(f"{command}\n{result.stdout}{result.stderr}")
    return output.strip()


@unittest.skipUnless(ENGINE and SHELL, "needs a virtual machine")
class Machine(unittest.TestCase):
    def setUp(self):
        sh("umount -A /mnt/a 2>/dev/null; umount /mnt/* 2>/dev/null; swapoff -a; for d in nvme0n1 sda sdb; do wipefs -qaf /dev/$d; dd if=/dev/zero of=/dev/$d bs=1M count=8 status=none; "
           "blockdev --rereadpt /dev/$d; done; udevadm settle; mkdir -p /mnt/a /mnt/b", check=False)
        self.engine = Engine(ENGINE)

    def tearDown(self):
        self.engine.close()
        self.engine.process.stdout.close()

    def table(self, disk, kind="gpt"):
        self.engine.do("tables", disk, type=kind)
        self.assertEqual(self.engine.device(disk)["table"], kind)

    def apply(self, success=True):
        result = self.engine.apply()
        log = [i for p in self.engine.progress for i in p["items"] if i["status"] == 3 or i["output"]]
        self.assertEqual(result["success"], success, "\n".join(i["text"] for i in log[-12:]))
        return result

    def fill(self, path, options="", size=40):
        """Files whose checksums can be compared later."""
        sh(f"mount {options} {path} /mnt/a && dd if=/dev/urandom of=/mnt/a/big bs=1M count={size} status=none && mkdir /mnt/a/d && for i in $(seq 50); do echo $i$RANDOM > /mnt/a/d/$i; done")
        return self.sums(None)

    def sums(self, path, options=""):
        if path:
            sh(f"mount {options} {path} /mnt/a")
        sums = sh("cd /mnt/a && find . -type f | sort | xargs sha256sum | sha256sum")
        sh("umount /mnt/a")
        return sums

    def resize(self, disk, path, **wanted):
        e = self.engine
        part = e.partition(disk, path)
        s = e.plan("resize", disk, part)["sizing"]
        before = wanted.get("before", s["before"]["value"])
        size = wanted.get("size", s["size"]["value"])
        e.do("resize", disk, part, before=before, size=size, after=s["total"] - before - size)


class FileSystems(Machine):
    def cycle(self, fs, options="", size=600, disk="/dev/nvme0n1"):
        """Creates, fills, and then does all that the engine says it can with this file system."""
        e = self.engine
        can = next(s for s in e.support["systems"] if s["fs"] == fs)
        self.assertTrue(can["create"], can)
        self.table(disk)
        first = "1" if disk[-1] not in "0123456789" else "p1"
        path = disk + first
        e.create(disk, e.partition(disk, "unallocated"), fs, size, before=300, label="Waldrich" if can["label"] else "", name="Test")
        self.apply()
        part = e.partition(disk, path)
        self.assertEqual((part["fs"], part["size"], part["start"], part["name"]), (fs, size * MIB, 300 * 2048, "Test"))
        if can["label"]:
            self.assertEqual(part["label"].upper(), "WALDRICH")
        sums = self.fill(path, options)
        e.do("refresh")
        used = e.partition(disk, path)["used"]
        done = ["create"]

        def verify(step):
            done.append(step)
            self.assertEqual(self.sums(path, options), sums, step)
            e.do("refresh")

        if can["grow"]:
            self.resize(disk, path, size=size + 200)
            self.apply()
            self.assertEqual(e.partition(disk, path)["size"], (size + 200) * MIB)
            self.assertLess(e.partition(disk, path)["lost"], 40 * MIB)
            verify("grow")
        if can["shrink"]:
            s = e.plan("resize", disk, e.partition(disk, path))["sizing"]
            self.assertGreaterEqual(s["size"]["min"] * MIB, used * 0.8)
            self.resize(disk, path, size=max(s["size"]["min"], size - 100))
            self.apply()
            verify("shrink")
        if can["move"]:
            for before in (100, 700):  # to the left over itself, then to the right
                self.resize(disk, path, before=before)
                self.apply()
                verify(f"move to {before}")
        if can["check"]:
            e.do("check", disk, e.partition(disk, path))
            self.apply()
            verify("check")
        if can["label"]:
            e.do("label", disk, e.partition(disk, path), value="OTHER")
            self.apply()
            self.assertEqual(e.partition(disk, path)["label"], "OTHER")
            verify("label")
        if can["uuid"]:
            if fs == "ntfs":  # Windows would check it after a resize, and until then ntfslabel refuses
                sh(f"ntfsfix -d {path}")
                e.do("refresh")
            old = e.partition(disk, path)["uuid"]
            e.do("uuid", disk, e.partition(disk, path))
            self.apply()
            self.assertNotEqual(e.partition(disk, path)["uuid"], old)
            verify("uuid")
        if can["copy"]:
            e.do("copy", disk, e.partition(disk, path))
            space = e.partition(disk, "unallocated")
            s = e.plan("paste", disk, space)["sizing"]
            e.do("paste", disk, space, before=s["before"]["value"], size=s["size"]["value"], after=s["after"]["value"])
            self.apply()
            sh(f"tune2fs -U random {path}" if fs.startswith("ext") else "true", check=False)
            self.assertEqual(self.sums(path.removesuffix("1") + "2", options), sums, "copy")
            done.append("copy")
        print(f"{fs}: {', '.join(done)}")


CASES = {"ext2": "", "ext3": "", "ext4": "", "btrfs": "", "xfs": "", "fat16": "", "fat32": "", "exfat": "", "ntfs": "-t ntfs3 -o force", "f2fs": ""}
for name, how in CASES.items():
    setattr(FileSystems, f"test_{name}", lambda self, fs=name, options=how: self.cycle(fs, options))


class Tables(Machine):
    def test_extended_with_logicals(self):
        e, disk = self.engine, "/dev/sda"
        self.table(disk, "msdos")
        e.create(disk, e.partition(disk, "unallocated"), "ext4", 500)
        e.create(disk, e.partition(disk, "unallocated"), "extended", 3000, type="extended")
        for size in (400, 600):
            inside = max((p for p in e.partitions(disk) if p["path"] == "unallocated" and len(p["index"]) == 2), key=lambda p: p["size"])
            e.create(disk, inside, "ext4", size, type="logical")
        self.apply()
        self.assertEqual([p["path"] for p in e.partitions(disk) if p["path"] != "unallocated"], ["/dev/sda1", "/dev/sda2", "/dev/sda5", "/dev/sda6"])
        sums = self.fill("/dev/sda6")
        e.do("refresh")
        # Without the first logical the second gets its number, and keeps its files
        e.do("delete", disk, e.partition(disk, "/dev/sda5"))
        self.apply()
        self.assertEqual(self.sums("/dev/sda5"), sums)
        e.do("refresh")
        extended = e.partition(disk, "/dev/sda2")
        self.assertNotIn("delete", extended["can"])
        s = e.plan("resize", disk, extended)["sizing"]
        self.assertGreaterEqual(s["size"]["min"], 600)
        self.resize(disk, "/dev/sda2", size=4000)
        self.apply()
        self.assertEqual(self.sums("/dev/sda5"), sums)

    def test_many_operations_in_one_go(self):
        e, disk = self.engine, "/dev/sda"
        self.table(disk)
        e.create(disk, e.partition(disk, "unallocated"), "fat32", 512, name="EFI")
        e.create(disk, e.partition(disk, "unallocated"), "swap", 512)
        e.create(disk, e.partition(disk, "unallocated"), "ext4", 2000, label="root")
        self.assertEqual(self.apply()["done"], 3)
        sums = self.fill("/dev/sda3")
        e.do("refresh")
        e.do("delete", disk, e.partition(disk, "/dev/sda2"))
        self.resize(disk, "/dev/sda3", before=0, size=2512)
        e.do("label", disk, e.partition(disk, "/dev/sda3"), value="home")
        e.do("name", disk, e.partition(disk, "/dev/sda3"), value="Home")
        self.assertEqual(self.apply()["done"], 4)
        home = e.partition(disk, "/dev/sda3")
        self.assertEqual((home["label"], home["name"], home["size"]), ("home", "Home", 2512 * MIB))
        self.assertEqual(self.sums("/dev/sda3"), sums)
        report = e.applied["report"]
        self.assertIn("</html>", report)
        self.assertIn("e2fsck", report)

    def test_swap_and_mount(self):
        e, disk = self.engine, "/dev/sda"
        self.table(disk)
        e.create(disk, e.partition(disk, "unallocated"), "swap", 300)
        e.create(disk, e.partition(disk, "unallocated"), "ext4", 600)
        self.apply()
        e.do("busy", disk, e.partition(disk, "/dev/sda1"))
        e.until("state") if "/dev/sda1" not in sh("cat /proc/swaps") else None
        self.assertTrue(e.partition(disk, "/dev/sda1")["busy"])
        self.assertNotIn("format", e.partition(disk, "/dev/sda1")["can"])
        self.assertIn("active", (e.ask("tables", disk), e.asked[-1]["title"])[1])
        e.do("busy", disk, e.partition(disk, "/dev/sda1"))
        self.assertNotIn("/dev/sda1", sh("cat /proc/swaps"))
        sh("echo '/dev/sda2 /mnt/b ext4 defaults 0 0' > /etc/fstab")
        e.do("refresh")
        part = e.partition(disk, "/dev/sda2")
        self.assertIn("mount", part["can"])
        e.do("mount", disk, part, point=0)
        self.assertIn("/mnt/b", sh("grep sda2 /proc/mounts"))
        # Mounted, ext4 only grows
        s = e.plan("resize", disk, e.partition(disk, "/dev/sda2"))["sizing"]
        self.assertTrue(s["fixedStart"])
        self.assertEqual(s["size"]["min"], 600)
        self.resize(disk, "/dev/sda2", size=900)
        self.apply()
        self.assertGreater(int(sh("df -m --output=size /mnt/b | tail -1")), 800)
        # In use: it can't be unmounted, and says why
        sh("(cd /mnt/b; setsid sleep 4 > /dev/null 2>&1 < /dev/null &)")
        e.do("busy", disk, e.partition(disk, "/dev/sda2"))
        self.assertIn("busy", e.asked[-1]["log"])
        sh("pkill sleep; sleep 0.2; : > /etc/fstab")
        e.do("refresh")
        e.do("busy", disk, e.partition(disk, "/dev/sda2"))
        self.assertFalse(e.partition(disk, "/dev/sda2")["busy"])


class Failures(Machine):
    def test_a_failure_stops_the_rest(self):
        e, disk = self.engine, "/dev/sda"
        self.table(disk)
        e.create(disk, e.partition(disk, "unallocated"), "ext4", 500)
        e.create(disk, e.partition(disk, "unallocated"), "ext4", 500)
        self.apply()
        e.do("format", disk, e.partition(disk, "/dev/sda1"), fs="ext4")
        e.do("format", disk, e.partition(disk, "/dev/sda2"), fs="btrfs")
        sh("mount /dev/sda1 /mnt/a")  # behind its back
        result = self.apply(success=False)
        self.assertEqual((result["done"], result["cancelled"]), (0, False))
        self.assertEqual(e.partition(disk, "/dev/sda2")["fs"], "ext4")
        self.assertEqual(e.state["operations"], [])
        sh("umount /mnt/a")

    def big(self, disk, fs="ext4", before=1000):
        e = self.engine
        self.table(disk)
        e.create(disk, e.partition(disk, "unallocated"), fs, 3000)
        self.apply()
        sums = self.fill(disk + "1", size=100)
        e.do("refresh")
        self.resize(disk, disk + "1", before=before)
        # So slow that there is time to do something
        name = os.path.basename(disk)
        sh(f"mkdir -p /sys/fs/cgroup; mount -t cgroup2 c /sys/fs/cgroup 2>/dev/null; echo +io > /sys/fs/cgroup/cgroup.subtree_control; mkdir -p /sys/fs/cgroup/slow; "
           f"echo \"$(cat /sys/block/{name}/dev) rbps=20000000\" > /sys/fs/cgroup/slow/io.max; echo $(pidof waldrich-disks-engine-bin) > /sys/fs/cgroup/slow/cgroup.procs")
        return sums

    def under_way(self, least=0.05):
        """Waits until part of the files are copied."""
        while True:
            event = self.engine.until("progress")
            if "copied" in event["text"] and event["fraction"] > least:
                self.assertLess(event["fraction"], 0.9)
                return

    def test_cancel_puts_the_files_back(self):
        e, disk = self.engine, "/dev/sda"
        sums = self.big(disk, "fat32", 40)
        e.send("apply")
        self.under_way(0.04)
        e.send("cancel", force=False)
        e.until("applied")
        e.until("state")
        self.assertEqual((e.applied["success"], e.applied["cancelled"]), (False, True))
        self.assertIn("rollback failed file system move", e.applied["report"])
        self.assertEqual(e.partition(disk, disk + "1")["start"], 2048)
        self.assertEqual(self.sums(disk + "1"), sums)

    def test_cancel_where_it_would_destroy(self):
        """e2image goes on with a move over itself, unless it is forced to stop."""
        e, disk = self.engine, "/dev/sda"
        sums = self.big(disk)
        e.send("apply")
        self.under_way()
        e.send("cancel", force=False)
        e.until("applied")
        e.until("state")
        self.assertEqual((e.applied["success"], e.applied["cancelled"]), (True, True))
        self.assertEqual(e.partition(disk, disk + "1")["start"], 2048 + 1000 * 2048)
        self.assertEqual(self.sums(disk + "1"), sums)

    def test_cancel_of_a_copy(self):
        e, disk = self.engine, "/dev/sda"
        sums = self.big(disk)
        e.do("undo")
        e.do("copy", disk, e.partition(disk, disk + "1"))
        space = e.partition(disk, "unallocated")
        s = e.plan("paste", disk, space)["sizing"]
        e.do("paste", disk, space, before=s["before"]["value"], size=s["size"]["value"], after=s["after"]["value"])
        e.send("apply")
        self.under_way()
        e.send("cancel", force=False)
        e.until("applied")
        e.until("state")
        self.assertEqual((e.applied["success"], e.applied["cancelled"]), (False, True))
        self.assertEqual(self.sums(disk + "1"), sums)

    def alone(self, stop):
        e, disk = self.engine, "/dev/sda"
        sums = self.big(disk)
        e.send("apply")
        self.under_way()
        stop(e)
        self.assertTrue(sh("pidof waldrich-disks-engine-bin"))
        end = time.monotonic() + 40
        while sh("pidof waldrich-disks-engine-bin", check=False):
            self.assertLess(time.monotonic(), end)
            time.sleep(0.5)
        self.assertEqual(sh("cat /sys/block/sda/sda1/start"), str(2048 + 1000 * 2048))
        self.assertEqual(self.sums(disk + "1"), sums)
        self.engine = Engine(ENGINE)

    def test_the_work_ends_without_the_interface(self):
        def stop(e):
            e.process.kill()
            e.process.wait()
        self.alone(stop)

    def test_the_work_ends_at_shutdown(self):
        self.alone(lambda e: sh("kill -TERM $(pidof waldrich-disks-engine-bin)"))


class Containers(Machine):
    def test_luks(self):
        e, disk = self.engine, "/dev/sda"
        self.table(disk)
        e.create(disk, e.partition(disk, "unallocated"), "unformatted", 1000)
        self.apply()
        sh("printf secret | cryptsetup luksFormat -q --pbkdf pbkdf2 --pbkdf-force-iterations 1000 /dev/sda1 -")
        sh("printf secret | cryptsetup luksOpen /dev/sda1 t - && mkfs.ext4 -q /dev/mapper/t && udevadm settle && cryptsetup close t")
        e.do("refresh")
        part = e.partition(disk, "/dev/sda1")
        self.assertEqual((part["fs"], part["encrypted"], part["open"]), ("luks", True, False))
        self.assertIn("crypt", part["can"])
        # Wrong, then given up, then right
        e.answers["Passphrase"] = "wrong"
        e.send("crypt", device=disk, partition=part["index"], revision=e.state["revision"])
        e.until("ask")
        e.answers["Passphrase"] = ""
        self.assertIn("Failed", e.until("ask")["error"])
        e.answers["Passphrase"] = "secret"
        e.do("crypt", disk, part)
        part = e.partition(disk, "/dev/sda1")
        self.assertEqual((part["fs"], part["open"], part["fsText"]), ("ext4", True, "[Encrypted] ext4"))
        sums = self.fill("/dev/mapper/sda1_crypt")
        e.do("refresh")
        s = e.plan("resize", disk, e.partition(disk, "/dev/sda1"))["sizing"]
        self.assertTrue(s["fixedStart"])
        self.assertGreater(s["size"]["min"], 16)
        for size in (1500, 700):
            self.resize(disk, "/dev/sda1", size=size)
            self.apply()
            self.assertEqual(e.partition(disk, "/dev/sda1")["size"], size * MIB)
            self.assertEqual(self.sums("/dev/mapper/sda1_crypt"), sums)
            e.do("refresh")
        e.do("crypt", disk, e.partition(disk, "/dev/sda1"))
        self.assertFalse(e.partition(disk, "/dev/sda1")["open"])
        # The passphrase is remembered while the engine runs
        asked = len(e.asked)
        e.do("crypt", disk, e.partition(disk, "/dev/sda1"))
        self.assertEqual((e.partition(disk, "/dev/sda1")["open"], len(e.asked)), (True, asked))
        e.do("crypt", disk, e.partition(disk, "/dev/sda1"))

    def test_lvm(self):
        e, disk = self.engine, "/dev/sda"
        self.table(disk)
        e.create(disk, e.partition(disk, "unallocated"), "lvm", 1000)
        self.apply()
        sh("lvm vgcreate -qq glass /dev/sda1 && lvm lvcreate -qq -y -L 200M -n pane glass")
        e.do("refresh")
        part = e.partition(disk, "/dev/sda1")
        self.assertEqual((part["group"], part["busy"], part["volumes"], part["members"]), ("glass", True, ["pane"], ["/dev/sda1"]))
        self.assertNotIn("delete", part["can"])
        e.do("busy", disk, part)
        part = e.partition(disk, "/dev/sda1")
        self.assertFalse(part["busy"])
        e.do("delete", disk, part, wait="ask")
        self.assertIn("non-empty LVM2", e.asked[-1]["title"])
        self.assertEqual(e.state["operations"], [])
        e.answers["non-empty LVM2"] = "yes"
        e.do("delete", disk, part)
        self.apply()
        self.assertEqual(e.partitions(disk)[0]["path"], "unallocated")

    def test_between_disks(self):
        e = self.engine
        self.table("/dev/sda")
        self.table("/dev/sdb", "msdos")
        e.create("/dev/sda", e.partition("/dev/sda", "unallocated"), "ext4", 500, label="Source")
        e.create("/dev/sdb", e.partition("/dev/sdb", "unallocated"), "fat32", 800)
        self.apply()
        sums = self.fill("/dev/sda1")
        e.do("refresh")
        e.do("copy", "/dev/sda", e.partition("/dev/sda", "/dev/sda1"))
        target = e.partition("/dev/sdb", "/dev/sdb1")
        self.assertIn("paste", target["can"])
        e.do("paste", "/dev/sdb", target)
        self.assertIn("pasted into an existing", e.asked[-1]["title"])
        self.apply()
        copy = e.partition("/dev/sdb", "/dev/sdb1")
        self.assertEqual((copy["fs"], copy["label"], copy["size"]), ("ext4", "Source", 800 * MIB))
        self.assertLess(copy["lost"], 20 * MIB)
        self.assertEqual(self.sums("/dev/sdb1"), sums)


if __name__ == "__main__":
    unittest.main()
