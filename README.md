<div align="center">

<img src="data/icon.svg" alt="" width="96">

# Waldrich Disks

**A partition manager of dark and light glass for KDE Plasma 6, with the engine of GParted.**

![KDE Plasma 6](https://img.shields.io/badge/KDE_Plasma-6-1D99F3?logo=kde&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6-41CD52?logo=qt&logoColor=white)
[![GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-green)](LICENSE)

<a href="docs/demo.mp4"><img src="docs/demo.webp" alt="26-second tour: a partition is resized by dragging, a btrfs one is created next to it, both are applied, an encrypted one is unlocked, and the dark and light glass" width="100%"></a>

<img src="docs/dark.webp" alt="A disk with an extended partition in dark glass, and one operation pending" width="860">
<img src="docs/light.webp" alt="Another disk in light glass, with a mounted ext4 partition chosen" width="860">

</div>

Made to sit next to [Vitro](https://github.com/jvwaldrich0/vitro) and [Waldrich Calculator](https://github.com/jvwaldrich0/waldrich-calculator). It works with any Plasma theme, and follows your colors and accent.

- **Everything GParted does**: create, resize, move, copy, paste, format, check and delete partitions; labels, names, UUIDs and flags; new partition tables; mount and unmount, swap, LUKS and LVM.
- **Nothing happens until you apply**: the operations wait in a list, and the disk is shown as it will be. As in GParted, flags, new partition tables, mounting and opening encryption are the exceptions.
- **Every step is told** while it works, with a report that you can save.
- **The window isn't root.** Only the engine is, after you give the password, and it checks again everything that the window asks for.
- **It finishes what it started**: if the window closes or crashes, the engine first ends the work on the disk. The computer doesn't go to sleep meanwhile.

Keep a copy of what matters before changing partitions.

## Install

You need Qt 6.8 or later, KConfig 6, KWindowSystem 6, glibmm 2.4, libparted, polkit 126 or later, CMake and a C++20 compiler. On Arch Linux:

```sh
sudo pacman -S --needed base-devel git cmake gettext qt6-declarative qt6-tools kconfig kwindowsystem glibmm parted polkit
git clone https://github.com/jvwaldrich0/waldrich-disks
cd waldrich-disks
./install.sh
```

It installs in `/usr/local`, since the engine runs as root and only root may be able to change it. In the menu its name is the one of a partition manager in your language. `./install.sh --remove` takes it out.

What can be done with each file system depends on its programs. The disks button at the bottom left shows what there is and which package is missing: `btrfs-progs`, `dosfstools`, `exfatprogs`, `f2fs-tools`, `mtools`, `ntfs-3g`, `xfsprogs` and others.

## Keyboard

| Keys | |
|---|---|
| `↑` `↓` | Choose a partition |
| `Enter` | Resize or move, or create in unallocated space |
| `Insert` / `Delete` | New partition / delete |
| `Ctrl+C` / `Ctrl+V` | Copy / paste a partition |
| `Ctrl+Z` | Undo the last operation |
| `Ctrl+Enter` | Apply |
| `Ctrl+R` | Read the disks again |
| `Ctrl+I` | Show or hide the information |

## How it is made

`engine/gparted` is the core of GParted 1.8.1 without its windows; [its README](engine/gparted/README.md) lists what was changed. `engine/` puts on top what its main window did, and talks in lines of JSON by stdin and stdout. `qml/` and `src/` are the interface. [tests/README.md](tests/README.md) tells how it is tested on virtual disks.

## Status

Early, and developed on one machine: Arch Linux, Plasma 6.7, Qt 6.12, X11. It is meant for Wayland too, but hasn't been verified there yet, nor has software RAID. The interface is in English, Portuguese and Spanish, and what comes from the engine in the sixty languages of GParted.

## License

[GPL-3.0-or-later](LICENSE); the files that come from GParted are GPL-2.0-or-later. See [AUTHORS](AUTHORS). This is not the GParted project: report problems with this program here, not there.
