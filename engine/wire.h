// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <functional>
#include <glibmm/ustring.h>
#include <queue>

inline QString q(const Glib::ustring &text)
{
    return QString::fromUtf8(text.data(), qsizetype(text.bytes()));
}
inline Glib::ustring u(const QString &text)
{
    return text.toStdString();
}

// One JSON object per line: commands come from the interface by stdin, and events go back by stdout.
class Wire
{
public:
    Wire();
    void run(std::function<void(const QJsonObject &)> handler); // until the interface goes away and nothing is running
    void send(const char *event, QJsonObject data);

    // Shows the text and waits. Returns the id of the button, or what was typed if there is a field;
    // without an interface to answer, or if it was cancelled, an empty string.
    QString ask(QJsonObject question);
    void tell(const char *kind, const Glib::ustring &title, const Glib::ustring &text = {}, const Glib::ustring &log = {});

    // Runs while the interface shows it as busy.
    void busy(const Glib::ustring &text, const std::function<void()> &work, const std::function<Glib::ustring()> &status = {});

    std::function<void(bool force)> cancelled;

private:
    bool readable(int fd);
    void close_down();
    void receive(const QByteArray &line);
    bool next();

    std::function<void(const QJsonObject &)> m_handler;
    std::queue<QJsonObject> m_commands;
    QByteArray m_buffer;
    QString m_answer;
    int m_out = -1;
    int m_question = 0;
    bool m_asking = false, m_running = false, m_closed = false;
};
