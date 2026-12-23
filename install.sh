#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Build Vitro Disks and install it in /usr/local, or remove it. Only the copy at the end uses sudo:
# the engine runs as root, so nobody else may be able to write where it is.
# usage: install.sh [--remove]
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); build=${BUILD_DIR:-$here/build}
prefix=/usr/local; id=io.github.jvwaldrich0.VitroDisks

refresh() { # the menu and the icons, where these tools exist
    kbuildsycoca6 > /dev/null 2>&1 || true
}

if [[ ${1:-} == --remove ]]; then
    sudo rm -rf "$prefix/libexec/vitro-disks"
    sudo rm -f "$prefix/bin/vitro-disks" "$prefix/share/applications/$id.desktop" "$prefix/share/icons/hicolor/scalable/apps/$id.svg" \
        "$prefix/share/polkit-1/actions/$id.policy" "$prefix"/share/locale/*/LC_MESSAGES/vitro-disks-engine.mo
    refresh
    echo "Removed."
    exit
fi
if [[ $EUID == 0 ]]; then
    echo "Run it as yourself. It asks for the password when it needs it." >&2
    exit 1
fi

cmake -S "$here" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DBUILD_ENGINE=ON -DBUILD_INTERFACE=ON > /dev/null
cmake --build "$build" -j"${JOBS:-$(nproc)}" > /dev/null
echo "Built. Installing in $prefix:"
watched=1; [[ -d $prefix/share/polkit-1/actions ]] || watched=0 # polkit only looks at folders that existed when it started
sudo cmake --install "$build" > /dev/null
refresh
echo "Installed. It is in the applications menu as a partition manager, in your language."
((watched)) || echo "Until the computer starts again, the password prompt shows a generic text. It works the same."
