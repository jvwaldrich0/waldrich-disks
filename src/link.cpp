// SPDX-License-Identifier: GPL-3.0-or-later
#include "link.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtQml>

Link::Link(QObject *parent)
    : QObject(parent)
{
}

Link::~Link()
{
    if (!m_process)
        return;
    // The engine ends by itself when nobody is left to talk to, and first finishes what it's doing to a disk.
    // As root's, it can't be killed from here anyway; this only avoids that QProcess tries.
    m_process->disconnect(this);
    m_process->closeWriteChannel();
    if (!m_process->waitForFinished(3000))
        m_process->setParent(nullptr);
}

void Link::start()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->deleteLater();
    }
    m_buffer.clear();
    m_errors.clear();
    m_waiting.clear();
    m_process = new QProcess(this);

    QStringList command = QProcess::splitCommand(qEnvironmentVariable("WALDRICH_DISKS_ENGINE"));
    if (command.isEmpty()) {
        const QString engine = QStringLiteral(ENGINE_DIR "/waldrich-disks-engine");
        if (!QFileInfo(engine).isExecutable())
            return setState(Missing, engine);
        command = {QStringLiteral("pkexec"), engine};
    }
    setState(Waiting);
    setBusy(true);

    // Not in the group of the terminal: Ctrl+C there must not reach the commands that work on a disk
    QProcess::UnixProcessParameters parameters;
    parameters.flags = QProcess::UnixProcessFlag::CreateNewSession;
    m_process->setUnixProcessParameters(parameters);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &Link::read);
    connect(m_process, &QProcess::readyReadStandardError, this, [this] {
        const QByteArray text = m_process->readAllStandardError();
        fputs(text.constData(), stderr);
        m_errors = (m_errors + text).right(2000);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            setBusy(false);
            setState(Gone, m_process->errorString());
        }
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        read();
        if (std::exchange(m_applying, false))
            Q_EMIT applyingChanged();
        setBusy(false);
        // These two are of pkexec: closed without a password, and not allowed
        const bool refused = m_hello.isEmpty() && status == QProcess::NormalExit && (code == 126 || code == 127);
        setState(refused ? Refused : Gone, QString::fromLocal8Bit(m_errors).trimmed());
    });
    m_hello = {};
    Q_EMIT helloChanged();
    m_process->start(command.takeFirst(), command);
    send(QStringLiteral("hello"));
}

void Link::send(const QString &verb, const QJsonObject &data)
{
    if (!m_process || m_process->state() == QProcess::NotRunning)
        return;
    QJsonObject command = data;
    command[u"do"] = verb;
    m_process->write(QJsonDocument(command).toJson(QJsonDocument::Compact) + '\n');
}

void Link::act(const QString &verb, const QString &device, const QJsonArray &partition, const QJsonObject &data)
{
    QJsonObject command = data;
    command[u"device"] = device;
    if (!partition.isEmpty()) {
        command[u"partition"] = partition;
        command[u"revision"] = m_revision;
    }
    send(verb, command);
}

void Link::request(const QString &verb, const QString &device, const QJsonArray &partition, const QJsonObject &data, const QJSValue &done)
{
    QJsonObject command = data;
    command[u"seq"] = ++m_seq;
    m_waiting.insert(m_seq, done);
    act(verb, device, partition, command);
}

void Link::read()
{
    m_buffer += m_process->readAllStandardOutput();
    qsizetype from = 0;
    for (qsizetype end; (end = m_buffer.indexOf('\n', from)) >= 0; from = end + 1)
        receive(QJsonDocument::fromJson(QByteArrayView(m_buffer).sliced(from, end - from).toByteArray()).object());
    m_buffer.remove(0, from);
}

void Link::receive(const QJsonObject &event)
{
    const QString kind = event[u"event"].toString();
    if (kind == u"state") {
        m_revision = event[u"revision"].toInt();
        m_devices = event[u"devices"].toArray();
        m_operations = event[u"operations"].toArray();
        m_copied = event[u"copied"].toString();
        setBusy(false);
        Q_EMIT disksChanged();
        setState(Ready);
    } else if (kind == u"busy") {
        setBusy(true, event[u"text"].toString());
    } else if (kind == u"idle") {
        setBusy(false);
    } else if (kind == u"support") {
        m_systems = event[u"systems"].toArray();
        Q_EMIT systemsChanged();
    } else if (kind == u"hello") {
        m_hello = event;
        Q_EMIT helloChanged();
    } else if (kind == u"ask") {
        Q_EMIT asked(event);
    } else if (kind == u"reply") {
        const QJSValue done = m_waiting.take(event[u"seq"].toInt());
        if (QJSEngine *engine = qjsEngine(this); engine && done.isCallable()) {
            const QJSValue result = done.call({engine->toScriptValue(event)});
            if (result.isError())
                qWarning("%s", qPrintable(result.toString()));
        }
    } else if (kind == u"applying") {
        m_applying = true;
        Q_EMIT applyingChanged();
        Q_EMIT started(event);
    } else if (kind == u"progress") {
        Q_EMIT progressed(event);
    } else if (kind == u"applied") {
        m_applying = false;
        Q_EMIT applyingChanged();
        Q_EMIT applied(event);
    }
}

void Link::setState(State state, const QString &failure)
{
    if (m_state == state && m_failure == failure)
        return;
    m_state = state;
    m_failure = failure;
    Q_EMIT stateChanged();
}

void Link::setBusy(bool busy, const QString &text)
{
    if (m_busy == busy && m_busyText == text)
        return;
    m_busy = busy;
    m_busyText = text;
    Q_EMIT busyChanged();
}

QUrl Link::saveReport(const QString &html) const
{
    QDir folder(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    if (!folder.mkpath(QStringLiteral(".")))
        return {};
    const QString time = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd-HHmmss"));
    const QString path = folder.filePath(QStringLiteral("waldrich-disks-%1.html").arg(time));
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(html.toUtf8()) < 0 || !file.commit())
        return {};
    return QUrl::fromLocalFile(path);
}
