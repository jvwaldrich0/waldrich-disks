// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The engine of GParted waits for threads and commands in nested runs of the GTK main loop.
// This is the same loop from GLib alone, so that nothing graphical runs as root.
#include <glibmm/main.h>
#include <vector>

namespace Gtk
{
class Main
{
public:
    static void run()
    {
        auto loop = Glib::MainLoop::create();
        loops().push_back(loop);
        loop->run();
        loops().pop_back();
    }
    static void quit()
    {
        if (!loops().empty())
            loops().back()->quit();
    }
    static bool events_pending() { return Glib::MainContext::get_default()->pending(); }
    static bool iteration() { return Glib::MainContext::get_default()->iteration(true); }

private:
    static std::vector<Glib::RefPtr<Glib::MainLoop>> &loops()
    {
        static std::vector<Glib::RefPtr<Glib::MainLoop>> stack;
        return stack;
    }
};
}
