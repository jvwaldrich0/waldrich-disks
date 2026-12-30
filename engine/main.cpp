// SPDX-License-Identifier: GPL-3.0-or-later
// The part of Waldrich Disks that runs as root. It has no window: the interface talks to it by stdin and stdout.
#include "session.h"

#include <clocale>
#include <glibmm/init.h>
#include <iostream>
#include <libintl.h>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    setlocale(LC_ALL, "");
    bindtextdomain(GETTEXT_PACKAGE, LOCALE_DIR);
    bind_textdomain_codeset(GETTEXT_PACKAGE, "UTF-8");
    textdomain(GETTEXT_PACKAGE);

    // Images of disks can be looked at, and the operations planned, by anyone who can open them
    std::vector<Glib::ustring> paths(argv + 1, argv + argc);
    bool images = !paths.empty();
    for (const Glib::ustring &path : paths) {
        struct stat info;
        images = images && stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode);
    }
    if (getuid() != 0 && !images) {
        std::cerr << _("Root privileges are required for running GParted") << std::endl;
        return 1;
    }

    Glib::init();
    GParted::GParted_Core::mainthread = Glib::Thread::self();
    Wire wire;
    Session session(wire, paths);
    wire.run([&](const QJsonObject &command) { session.handle(command); });
    return 0;
}
