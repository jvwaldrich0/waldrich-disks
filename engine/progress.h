// SPDX-License-Identifier: GPL-2.0-or-later
// Ported from Dialog_Progress of GParted, (C) Bart Hakvoort, Curtis Gedak, Mike Fleetwood and others.
#pragma once

#include "Device.h"
#include "Operation.h"
#include "wire.h"
#include <map>

// Applies the operations one by one and tells the interface what is going on.
class Progress
{
public:
    Progress(Wire &wire, const std::vector<GParted::Device> &devices, GParted::OperationVector &operations);
    void apply(const std::function<bool(GParted::Operation *)> &work);
    QString report() const; // the page of details, as GParted saves it

private:
    void update(const GParted::OperationDetail &detail);
    void flush();

    Wire &m_wire;
    const std::vector<GParted::Device> &m_devices;
    GParted::OperationVector &m_operations;
    std::map<Glib::ustring, QJsonObject> m_changed; // by path, since the output of a command changes many times a second
    std::vector<Glib::ustring> m_order;
    std::map<Glib::ustring, GParted::OperationDetailStatus> m_statuses;
    QString m_step, m_progressText;
    double m_fraction = -1;
    size_t m_current = 0;
    int m_warnings = 0;
    bool m_cancelled = false;
};
