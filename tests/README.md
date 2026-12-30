# Tests

`test_plan.py` plans operations on images of disks, without root. `ctest --test-dir build` runs it.

`test_apply.py` **erases disks**: it creates, fills, resizes, moves, copies and checks file systems, and compares the files afterwards. It only runs against a virtual machine, with two commands that reach it:

- `ENGINE`: talks to the engine that runs as root in there, by stdin and stdout.
- `SHELL_COMMAND`: a root shell in there, which reads its commands from stdin.

The machine needs an NVMe disk of 20 GB (`nvme0n1`) and SCSI disks of 16 GB (`sda`) and 8 GB (`sdb`), without anything on them, and socat:

```sh
# in the machine, as root
socat TCP-LISTEN:5000,fork,reuseaddr EXEC:/path/to/waldrich-disks-engine-bin &
socat -t60 TCP-LISTEN:5001,fork,reuseaddr EXEC:/bin/bash,stderr &

# outside, with these ports forwarded to 127.0.0.1 only
ENGINE="socat -t100 - TCP:127.0.0.1:5000" SHELL_COMMAND="socat -t50 - TCP:127.0.0.1:5001" python3 tests/test_apply.py
```

The interface runs with another engine too: `WALDRICH_DISKS_ENGINE="socat -t100 - TCP:127.0.0.1:5000" build/waldrich-disks`.
