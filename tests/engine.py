# SPDX-License-Identifier: GPL-3.0-or-later
"""Talks to the engine as the interface does."""
import json
import select
import subprocess
import time


class Engine:
    def __init__(self, command):
        self.process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)
        self.buffer = b""
        self.seq = 0
        self.state = self.support = self.applied = self.greeting = None
        self.asked = []  # what the engine asked or told
        self.progress = []
        self.answers = {}  # text in the title -> answer
        self.send("hello")
        self.until("state")

    def send(self, verb, **data):
        self.process.stdin.write(json.dumps({"do": verb, **data}).encode() + b"\n")

    def event(self, timeout=50):
        end = time.monotonic() + timeout
        while b"\n" not in self.buffer:
            if not select.select([self.process.stdout], [], [], max(0, end - time.monotonic()))[0]:
                raise TimeoutError("the engine said nothing")
            data = self.process.stdout.read(65536)
            if not data:
                raise EOFError("the engine is gone")
            self.buffer += data
        line, self.buffer = self.buffer.split(b"\n", 1)
        event = json.loads(line)
        kind = event["event"]
        if kind in ("state", "support", "applied"):
            setattr(self, kind, event)
        elif kind == "hello":
            self.greeting = event
        elif kind == "progress":
            self.progress.append(event)
        elif kind == "ask":
            self.asked.append(event)
            default = "" if event["kind"] == "password" or "confirm" in event or "buttons" in event else "ok"
            self.send("answer", id=event["id"], value=next((a for t, a in self.answers.items() if t in event["title"]), default))
        return event

    def until(self, kind, **match):
        while True:
            event = self.event()
            if event["event"] == kind and all(event.get(k) == v for k, v in match.items()):
                return event

    def device(self, path):
        return next(d for d in self.state["devices"] if d["path"] == path)

    def partitions(self, device):
        """All of them, with the logical ones after the extended one that they are in."""
        return [x for p in self.device(device)["partitions"] for x in [p, *p.get("logicals", [])]]

    def partition(self, device, path):
        """By path, or the largest space for "unallocated"."""
        return max((p for p in self.partitions(device) if p["path"] == path), key=lambda p: p["size"])

    def ask(self, verb, device, partition=None, **data):
        """A command with a reply."""
        self.seq += 1
        where = {"partition": partition["index"], "revision": self.state["revision"]} if partition else {}
        self.send(verb, device=device, seq=self.seq, **where, **data)
        return self.until("reply", seq=self.seq)

    def do(self, verb, device=None, partition=None, wait="state", **data):
        """A command after which the state comes."""
        if device:
            data["device"] = device
        if partition:
            data.update(partition=partition["index"], revision=self.state["revision"])
        self.send(verb, **data)
        return self.until(wait)

    def plan(self, what, device, partition):
        return self.ask("plan", device, partition, **{"for": what})

    def create(self, device, space, fs, size=None, before=None, type="primary", **data):
        plan = next(s for s in self.plan("create", device, space)["systems"] if s["fs"] == fs)
        before = plan["before"]["min"] if before is None else before
        size = min(plan["size"]["max"], plan["total"] - before) if size is None else size
        return self.do("create", device, space, fs=fs, type=type, before=before, size=size, after=plan["total"] - before - size, **data)

    def apply(self):
        self.progress = []
        self.send("apply")
        self.until("applied")
        self.until("state")
        return self.applied

    def close(self):
        self.process.stdin.close()
        return self.process.wait(10)
