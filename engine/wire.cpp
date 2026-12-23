// SPDX-License-Identifier: GPL-3.0-or-later
#include "wire.h"

#include <QJsonDocument>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <glib-unix.h>
#include <gtkmm/main.h>
#include <unistd.h>

Wire::Wire()
{
    // Anything that a library prints goes to stderr, never in the middle of an event
    m_out = fcntl(STDOUT_FILENO, F_DUPFD_CLOEXEC, 10);
    dup2(STDERR_FILENO, STDOUT_FILENO);
    // If the interface goes away, what was already started on the disk has to finish.
    // Handlers that do nothing, as ignored signals would also be ignored by the commands, which are cancelled by SIGINT.
    for (int number : {SIGPIPE, SIGHUP, SIGINT}) {
        struct sigaction action = {};
        action.sa_handler = [](int) {};
        action.sa_flags = SA_RESTART;
        sigaction(number, &action, nullptr);
    }
}

void Wire::run(std::function<void(const QJsonObject &)> handler)
{
    m_handler = std::move(handler);
    fcntl(STDIN_FILENO, F_SETFL, fcntl(STDIN_FILENO, F_GETFL) | O_NONBLOCK);
    g_unix_fd_add(STDIN_FILENO, GIOCondition(G_IO_IN | G_IO_HUP | G_IO_ERR), [](int fd, GIOCondition, gpointer self) -> gboolean {
        return static_cast<Wire *>(self)->readable(fd);
    }, this);
    // The same as the interface going away: a log out or a shutdown must not leave a partition half moved
    g_unix_signal_add(SIGTERM, [](gpointer self) -> gboolean {
        static_cast<Wire *>(self)->close_down();
        return true;
    }, this);
    if (!m_closed)
        Gtk::Main::run();
}

void Wire::close_down()
{
    m_closed = true;
    if (m_asking) {
        m_asking = false;
        m_answer.clear();
        Gtk::Main::quit();
    } else if (!m_running) {
        Gtk::Main::quit();
    }
}

bool Wire::readable(int fd)
{
    char data[4096];
    const ssize_t count = read(fd, data, sizeof data);
    if (count < 0 && (errno == EAGAIN || errno == EINTR))
        return true;
    if (count <= 0) {
        close_down();
        return false;
    }
    m_buffer.append(data, count);
    for (qsizetype end; (end = m_buffer.indexOf('\n')) >= 0;) {
        const QByteArray line = m_buffer.left(end);
        m_buffer.remove(0, end + 1);
        receive(line);
    }
    return true;
}

void Wire::receive(const QByteArray &line)
{
    const QJsonObject command = QJsonDocument::fromJson(line).object();
    const QString name = command[u"do"].toString();
    if (name == u"answer") {
        if (m_asking && command[u"id"].toInt() == m_question) {
            m_asking = false;
            m_answer = command[u"value"].toString();
            Gtk::Main::quit();
        }
    } else if (name == u"cancel") {
        if (cancelled)
            cancelled(command[u"force"].toBool());
    } else if (!name.isEmpty()) {
        m_commands.push(command);
        // Not from here: GLib doesn't read this file again while its own callback runs, and commands wait for answers
        if (!m_running)
            g_idle_add([](gpointer self) -> gboolean { return static_cast<Wire *>(self)->next(); }, this);
        m_running = true;
    }
}

bool Wire::next()
{
    while (!m_commands.empty() && !m_closed) {
        const QJsonObject command = m_commands.front();
        m_commands.pop();
        m_handler(command);
    }
    m_running = false;
    if (m_closed)
        Gtk::Main::quit();
    return false;
}

void Wire::send(const char *event, QJsonObject data)
{
    data[u"event"] = QLatin1StringView(event);
    const QByteArray line = QJsonDocument(data).toJson(QJsonDocument::Compact) + '\n';
    for (qsizetype done = 0; done < line.size() && m_out >= 0;) {
        const ssize_t count = write(m_out, line.constData() + done, line.size() - done);
        if (count >= 0) {
            done += count;
        } else if (errno != EINTR) {
            close(m_out);
            m_out = -1;
        }
    }
}

QString Wire::ask(QJsonObject question)
{
    if (m_closed)
        return {};
    question[u"id"] = ++m_question;
    m_answer.clear();
    m_asking = true;
    send("ask", question);
    Gtk::Main::run();
    return m_answer;
}

void Wire::tell(const char *kind, const Glib::ustring &title, const Glib::ustring &text, const Glib::ustring &log)
{
    ask({{"kind", QLatin1StringView(kind)}, {"title", q(title)}, {"text", q(text)}, {"log", q(log)}});
}

void Wire::busy(const Glib::ustring &text, const std::function<void()> &work, const std::function<Glib::ustring()> &status)
{
    send("busy", {{"text", q(text)}});
    Glib::ustring last = text;
    sigc::connection timer;
    if (status) {
        timer = Glib::signal_timeout().connect([&] {
            const Glib::ustring now = status();
            if (!now.empty() && now != last)
                send("busy", {{"text", q(last = now)}});
            return true;
        }, 100);
    }
    work();
    timer.disconnect();
    send("idle", {});
}
