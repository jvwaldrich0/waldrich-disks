// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJSValue>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

// The way to the engine, which runs as root: a command goes as a line of JSON, and events come back.
class Link : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString failure READ failure NOTIFY stateChanged)
    Q_PROPERTY(QJsonObject hello READ hello NOTIFY helloChanged)
    Q_PROPERTY(QJsonArray systems READ systems NOTIFY systemsChanged)
    Q_PROPERTY(QJsonArray devices READ devices NOTIFY disksChanged)
    Q_PROPERTY(QJsonArray operations READ operations NOTIFY disksChanged)
    Q_PROPERTY(QString copied READ copied NOTIFY disksChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString busyText READ busyText NOTIFY busyChanged)
    Q_PROPERTY(bool applying READ applying NOTIFY applyingChanged)

public:
    enum State { Waiting, Ready, Missing, Refused, Gone };
    Q_ENUM(State)

    explicit Link(QObject *parent = nullptr);
    ~Link() override;

    State state() const { return m_state; }
    QString failure() const { return m_failure; }
    QJsonObject hello() const { return m_hello; }
    QJsonArray systems() const { return m_systems; }
    QJsonArray devices() const { return m_devices; }
    QJsonArray operations() const { return m_operations; }
    QString copied() const { return m_copied; }
    bool busy() const { return m_busy; }
    QString busyText() const { return m_busyText; }
    bool applying() const { return m_applying; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void send(const QString &verb, const QJsonObject &data = {});
    // About a partition of the last state that came.
    Q_INVOKABLE void act(const QString &verb, const QString &device, const QJsonArray &partition, const QJsonObject &data = {});
    // With an answer for the callback. It gets an object with "error" if the disks changed in the meantime.
    Q_INVOKABLE void request(const QString &verb, const QString &device, const QJsonArray &partition, const QJsonObject &data, const QJSValue &done);
    // The report of what was applied, as a file of this user. Where it is, or nothing if it can't be written.
    Q_INVOKABLE QUrl saveReport(const QString &html) const;

Q_SIGNALS:
    void stateChanged();
    void helloChanged();
    void systemsChanged();
    void disksChanged();
    void busyChanged();
    void applyingChanged();
    void asked(const QJsonObject &question);
    void started(const QJsonObject &event);
    void progressed(const QJsonObject &event);
    void applied(const QJsonObject &event);

private:
    void read();
    void receive(const QJsonObject &event);
    void setState(State state, const QString &failure = {});
    void setBusy(bool busy, const QString &text = {});

    QProcess *m_process = nullptr;
    QByteArray m_buffer, m_errors;
    QHash<int, QJSValue> m_waiting;
    int m_seq = 0, m_revision = 0;
    State m_state = Waiting;
    QString m_failure, m_copied, m_busyText;
    QJsonObject m_hello;
    QJsonArray m_systems, m_devices, m_operations;
    bool m_busy = false, m_applying = false;
};
