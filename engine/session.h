// SPDX-License-Identifier: GPL-2.0-or-later
// Ported from Win_GParted of GParted, (C) Bart Hakvoort, Curtis Gedak, Mike Fleetwood and others.
#pragma once

#include "Device.h"
#include "GParted_Core.h"
#include "Operation.h"
#include "sizing.h"
#include "wire.h"
#include <memory>
#include <vector>

// What the window of GParted does, without the window: the disks, the operations that wait and
// what may be done with each partition. The interface gets the whole state after each change.
class Session
{
public:
    Session(Wire &wire, const std::vector<Glib::ustring> &paths);
    void handle(const QJsonObject &command);

private:
    struct Target {
        size_t device = 0;
        const GParted::Partition *partition = nullptr;
    };
    struct Actions {
        bool create = false, remove = false, resize = false, copy = false, paste = false, format = false, crypt = false, busy = false;
        bool name = false, flags = false, check = false, label = false, uuid = false;
        bool mount = false;
        Glib::ustring busyText, cryptText;
    };

    void hello();
    void refresh();
    void rebuild(); // what the disks will look like, and tell the interface
    void sendSupport();
    QJsonObject deviceJson(size_t index) const;
    QJsonObject partitionJson(size_t device, const GParted::Partition &partition, const QJsonArray &index) const;

    bool locate(const QJsonObject &command, Target &target) const;
    Actions actions(const Target &target) const;
    bool pasteFits(const Target &target) const;

    void plan(const QJsonObject &command, const Target &target);
    void create(const QJsonObject &command, const Target &target);
    void resize(const QJsonObject &command, const Target &target);
    void paste(const QJsonObject &command, const Target &target);
    void remove(const Target &target);
    void format(const QJsonObject &command, const Target &target);
    void check(const Target &target);
    void label(const QJsonObject &command, const Target &target);
    void name(const QJsonObject &command, const Target &target);
    void uuid(const Target &target);
    void flags(const QJsonObject &command, const Target &target);
    void tables(const QJsonObject &command, size_t device);
    void toggleCrypt(const Target &target);
    void toggleBusy(const Target &target);
    void mount(const QJsonObject &command, const Target &target);
    void undo();
    void apply();

    std::unique_ptr<Sizing> resizing(const Target &target) const;
    std::unique_ptr<Sizing> pasting(const Target &target) const;
    void pasteOver(const Target &target);
    bool tooManyPrimaries(const Target &target);
    bool withoutTable(const Target &target);
    bool tableAllowed(size_t device);
    bool confirmLvm(GParted::OperationType type, const Target &target);
    bool passphraseForResize(const GParted::Partition &partition);
    bool openEncrypted(const GParted::Partition &partition, const char *entered, Glib::ustring &message);
    bool unmount(const GParted::Partition &partition, Glib::ustring &summary, Glib::ustring &log);
    bool nothingPending(const Target &target, const Glib::ustring &reason);

    void add(std::unique_ptr<GParted::Operation> operation);
    bool merge(const GParted::Operation &candidate);
    void renumber();

    Wire &m_wire;
    GParted::GParted_Core m_core;
    std::vector<GParted::Device> m_devices; // as they are
    std::vector<GParted::Device> m_shown; // as they will be, with the operations
    GParted::OperationVector m_operations;
    std::unique_ptr<GParted::Partition> m_copied;
    int m_newCount = 1;
    int m_revision = 0; // a command about an older state is refused: its partition may be another one by now
};
