// SPDX-License-Identifier: GPL-2.0-or-later
// Ported from Dialog_Base_Partition, Dialog_Partition_New, Dialog_Partition_Resize_Move and
// Dialog_Partition_Copy of GParted, (C) Bart Hakvoort, Curtis Gedak, Mike Fleetwood and others.
#pragma once

#include "Device.h"
#include "FileSystem.h"
#include "Partition.h"
#include <memory>

// Where a partition may start and end, in MiB, and the partition that results from a choice.
// The interface draws it; the limits are checked again here.
class Sizing
{
public:
    struct Range {
        long long min = 0, max = 0, value = 0;
        void set(double low, double high);
        void put(double wanted); // inside of the range
    };
    struct Choice {
        long long before = 0, size = 0, after = 0;
        GParted::PartitionAlignment alignment = GParted::ALIGN_MEBIBYTE;
    };

    // In unallocated space, for this file system.
    static Sizing create(const GParted::Device &device, const GParted::Partition &space, GParted::FSType fstype);
    static Sizing resize(const GParted::Device &device, const GParted::FS &fs, const GParted::FS_Limits &limits,
                         const GParted::Partition &partition, const GParted::PartitionVector &siblings);
    static Sizing paste(const GParted::Device &device, const GParted::FS &fs, const GParted::FS_Limits &limits,
                        const GParted::Partition &space, const GParted::Partition &copied);

    bool allows(const Choice &choice) const;
    bool changes(const Choice &choice) const;
    // For resize and paste.
    const GParted::Partition &result(const Choice &choice);
    const GParted::Partition &created(const Choice &choice, GParted::PartitionType type, GParted::FSType fstype, int number,
                                      const Glib::ustring &name, const Glib::ustring &label);

    Range before, size, after;
    long long total = 0; // MiB
    long long used = 0; // MiB that the partition can't be smaller than
    long long usedStart = -1; // where they are, in an extended partition
    bool fixedStart = false;

private:
    explicit Sizing(const GParted::Device &device);
    void resizeNormal(GParted::FS fs, GParted::FS_Limits limits, const GParted::PartitionVector &siblings);
    void resizeExtended(const GParted::PartitionVector &siblings);
    static void snap(const GParted::Device &device, GParted::Partition &partition);
    static void snapToCylinder(const GParted::Device &device, GParted::Partition &partition);
    static void snapToMebibyte(const GParted::Device &device, GParted::Partition &partition);

    GParted::Device m_device;
    std::unique_ptr<GParted::Partition> m_partition;
    GParted::Sector m_start = 0, m_length = 0;
    int m_minBefore = 0;
    long long m_origBefore = -1, m_origSize = -1, m_origAfter = -1;
    bool m_paste = false;
};
