The engine of [GParted](https://gparted.org) 1.8.1 (GPL-2.0-or-later), without its windows: how disks are read, how each
file system is created, checked, copied and resized, and how operations are queued and applied.

The files come from the tag `GPARTED_1_8_1` of https://gitlab.gnome.org/GNOME/gparted. The changes only take GTK out, except for the last ones:

- `include/Utils.h`, `src/Utils.cc`: without the functions that make labels, images and pixbufs.
- `include/Operation.h`: without the icon of the operation.
- `include/GParted_Core.h`, `src/GParted_Core.cc`: the questions of libparted go to `exception_prompt` instead of a GTK dialog.
- The same two files: a mutex around `thread_status_message`, which one thread writes while the other reads.
- `config.h`: written by hand.
- `src/f2fs.cc`: resizes with `-F` where `resize.f2fs` has it. Since f2fs-tools started to ask before resizing, it crashes
  when there is no terminal.

`Gtk::Main` comes from `../shim`. To see the exact difference, compare this folder with the tag.
