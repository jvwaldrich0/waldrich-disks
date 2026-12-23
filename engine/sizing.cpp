// SPDX-License-Identifier: GPL-2.0-or-later
// Ported from Dialog_Base_Partition, Dialog_Partition_New, Dialog_Partition_Resize_Move and
// Dialog_Partition_Copy of GParted, (C) Bart Hakvoort, Curtis Gedak, Mike Fleetwood and others.
#include "sizing.h"

#include "GParted_Core.h"
#include "PartitionVector.h"
#include <algorithm>
#include <cmath>

using namespace GParted;

static double mebibytes(Byte_Value bytes)
{
    return std::ceil(bytes / double(MEBIBYTE));
}
static double mebibytes(Sector sectors, Byte_Value sectorSize)
{
    return Utils::round(Utils::sector_to_unit(sectors, sectorSize, UNIT_MIB));
}

// A partition table, or the Extended Boot Record of a logical partition, needs the first MiB.
static int neededForBootRecord(const Partition &partition)
{
    return partition.inside_extended || partition.sector_start < MEBIBYTE / partition.sector_size ? 1 : 0;
}

void Sizing::Range::set(double low, double high)
{
    min = std::llround(low);
    max = std::max(min, std::llround(high));
    put(double(value));
}

void Sizing::Range::put(double wanted)
{
    value = std::clamp(std::llround(wanted), min, max);
}

Sizing::Sizing(const Device &device)
    : m_device(device)
{
}

Sizing Sizing::create(const Device &device, const Partition &space, FSType fstype)
{
    Sizing s(device);
    s.m_partition.reset(space.clone());
    s.m_minBefore = neededForBootRecord(space);
    s.m_start = space.sector_start;
    s.m_length = space.get_sector_length();
    s.total = mebibytes(s.m_length, space.sector_size);

    FS_Limits limits = GParted_Core::get_filesystem_limits(fstype, space);
    limits.min_size = std::min(std::max(limits.min_size, MEBIBYTE), space.get_byte_length());
    const Byte_Value most = (s.total - s.m_minBefore) * MEBIBYTE;
    if (!limits.max_size || limits.max_size > most)
        limits.max_size = most;
    s.before.set(s.m_minBefore, s.total - mebibytes(limits.min_size));
    s.size.set(mebibytes(limits.min_size), mebibytes(limits.max_size));
    s.after.set(0, s.total - s.m_minBefore - mebibytes(limits.min_size));
    s.before.put(s.m_minBefore);
    s.size.put(double(s.size.max));
    s.after.put(double(s.total - s.before.value - s.size.value));
    return s;
}

Sizing Sizing::resize(const Device &device, const FS &fs, const FS_Limits &limits, const Partition &partition, const PartitionVector &siblings)
{
    Sizing s(device);
    s.m_partition.reset(partition.clone());
    if (partition.type == TYPE_EXTENDED)
        s.resizeExtended(siblings);
    else
        s.resizeNormal(fs, limits, siblings);
    s.m_origBefore = s.before.value;
    s.m_origSize = s.size.value;
    s.m_origAfter = s.after.value;
    return s;
}

void Sizing::resizeNormal(FS fs, FS_Limits limits, const PartitionVector &partitions)
{
    // Without knowing the usage there is no minimum to shrink to.
    if (!m_partition->sector_usage_known() && m_partition->status != STAT_NEW && m_partition->fstype != FS_LINUX_SWAP)
        fs.shrink = FS::NONE;
    if (GParted_Core::filesystem_resize_disallowed(*m_partition)) {
        fs.shrink = FS::NONE;
        fs.grow = FS::NONE;
    }
    fixedStart = !(fs.move && !m_partition->busy && m_partition->type != TYPE_UNPARTITIONED);

    unsigned int t = 0;
    while (t < partitions.size() && !(partitions[t] == *m_partition))
        t++;

    Sector previous = 0, next = 0;
    const Partition *spaceBefore = nullptr;
    if (t >= 1 && t < partitions.size() && partitions[t - 1].type == TYPE_UNALLOCATED && !fixedStart) {
        previous = partitions[t - 1].get_sector_length();
        m_start = partitions[t - 1].sector_start;
        spaceBefore = &partitions[t - 1];
    } else {
        m_start = m_partition->sector_start;
    }
    const Sector mebibyte = MEBIBYTE / m_partition->sector_size;
    if (t + 1 < partitions.size() && partitions[t + 1].type == TYPE_UNALLOCATED) {
        next = partitions[t + 1].get_sector_length();
        // Keep 1 MiB for the Extended Boot Record of the next logical partition, if there is one.
        if (m_partition->type == TYPE_LOGICAL && next >= mebibyte) {
            Sector last = 0;
            for (unsigned int k = 0; k < partitions.size(); k++)
                last = std::max(last, partitions[k].sector_end);
            if (last - partitions[t + 1].sector_end > mebibyte)
                next -= mebibyte;
        }
    }

    m_minBefore = spaceBefore ? neededForBootRecord(*spaceBefore) : 0;
    m_length = previous + m_partition->get_sector_length() + next;
    total = mebibytes(m_length, m_partition->sector_size);

    const Sector smallest = m_partition->estimated_min_size();
    used = mebibytes(smallest, m_partition->sector_size);
    if ((fs.shrink && !m_partition->busy) || (fs.online_shrink && m_partition->busy)) {
        if (smallest > limits.min_size / m_partition->sector_size)
            limits.min_size = smallest * m_partition->sector_size;
        limits.min_size = std::max(limits.min_size, MEBIBYTE);
    } else {
        limits.min_size = m_partition->get_byte_length();
    }
    limits.max_size = fs.grow ? (total - m_minBefore) * MEBIBYTE : m_partition->get_byte_length();

    if (!fixedStart) {
        before.set(m_minBefore, total - mebibytes(limits.min_size));
        before.put(mebibytes(previous, m_partition->sector_size));
    }
    size.set(mebibytes(limits.min_size), mebibytes(limits.max_size));
    size.put(mebibytes(m_partition->get_sector_length(), m_partition->sector_size));
    after.set(mebibytes(!fs.grow && !fs.move ? next : 0, m_partition->sector_size), total - m_minBefore - mebibytes(limits.min_size));
    after.put(mebibytes(next, m_partition->sector_size));
}

void Sizing::resizeExtended(const PartitionVector &partitions)
{
    unsigned int t = 0;
    while (t < partitions.size() && partitions[t].type != TYPE_EXTENDED)
        t++;

    Sector previous = 0, next = 0;
    const Partition *spaceBefore = nullptr;
    if (t > 0 && t < partitions.size() && partitions[t - 1].type == TYPE_UNALLOCATED) {
        previous = partitions[t - 1].get_sector_length();
        m_start = partitions[t - 1].sector_start;
        spaceBefore = &partitions[t - 1];
    } else {
        m_start = m_partition->sector_start;
    }
    if (t + 1 < partitions.size() && partitions[t + 1].type == TYPE_UNALLOCATED)
        next = partitions[t + 1].get_sector_length();

    m_minBefore = spaceBefore ? neededForBootRecord(*spaceBefore) : 0;
    m_length = previous + m_partition->get_sector_length() + next;
    total = mebibytes(m_length, m_partition->sector_size);

    // What is used here goes from the start of the first logical partition to the end of the last.
    const Sector mebibyte = MEBIBYTE / m_partition->sector_size;
    Sector first = 0, last = 0, taken = 0;
    if (!(m_partition->logicals.size() == 1 && m_partition->logicals.back().type == TYPE_UNALLOCATED)) {
        first = m_partition->sector_end;
        last = m_partition->sector_start;
        const PartitionVector &logicals = m_partition->logicals;
        for (unsigned int i = 0; i < logicals.size(); i++) {
            if (logicals[i].type != TYPE_LOGICAL)
                continue;
            if (logicals[i].sector_start < first)
                first = std::max<Sector>(0, logicals[i].sector_start - mebibyte);
            last = std::max(last, logicals[i].sector_end);
        }
        taken = last - first;
    }
    const Byte_Value smallest = taken ? taken * m_partition->sector_size : MEBIBYTE;
    used = mebibytes(taken, m_partition->sector_size);
    usedStart = first ? mebibytes(first - m_start, m_partition->sector_size) : -1;

    if (first == 0)
        before.set(m_minBefore, total - m_minBefore - mebibytes(smallest));
    else
        before.set(m_minBefore, mebibytes(first - m_start, m_partition->sector_size));
    before.put(mebibytes(previous, m_partition->sector_size));
    size.set(mebibytes(smallest), total - m_minBefore);
    size.put(mebibytes(m_partition->get_sector_length(), m_partition->sector_size));
    if (first == 0)
        after.set(0, total - mebibytes(smallest) - m_minBefore);
    else
        after.set(0, mebibytes(m_length + m_start - first - taken, m_partition->sector_size));
    after.put(mebibytes(next, m_partition->sector_size));
}

Sizing Sizing::paste(const Device &device, const FS &fs, const FS_Limits &fsLimits, const Partition &space, const Partition &copied)
{
    Sizing s(device);
    FS_Limits limits = fsLimits;
    s.m_paste = true;
    s.m_minBefore = neededForBootRecord(space);
    s.m_start = space.sector_start;
    s.m_length = space.get_sector_length();
    s.total = mebibytes(s.m_length, space.sector_size);

    // The sectors may be of another size there
    const Sector sectors = (copied.get_byte_length() + (space.sector_size - 1)) / space.sector_size;
    const long long length = std::ceil(Utils::sector_to_unit(sectors, space.sector_size, UNIT_MIB));
    const Sector smallest = copied.estimated_min_size();
    s.used = mebibytes(smallest, copied.sector_size);

    if (fs.grow && !GParted_Core::filesystem_resize_disallowed(copied)) {
        const Byte_Value most = (s.total - s.m_minBefore) * MEBIBYTE;
        if (!limits.max_size || limits.max_size > most)
            limits.max_size = most;
    } else {
        limits.max_size = copied.get_byte_length();
    }
    if (fs.fstype == FS_XFS) // copied file by file, so it may get smaller
        limits.min_size = std::max(limits.min_size, smallest * copied.sector_size);
    else
        limits.min_size = length * MEBIBYTE;

    s.before.set(s.m_minBefore, s.total - mebibytes(limits.min_size));
    s.before.put(s.m_minBefore);
    s.size.set(mebibytes(limits.min_size), mebibytes(limits.max_size));
    s.size.put(double(length));
    s.after.set(0, s.total - s.m_minBefore - mebibytes(limits.min_size));
    s.after.put(double(s.total - s.m_minBefore - s.size.value));

    s.m_partition.reset(copied.clone());
    s.m_partition->device_path = space.device_path;
    s.m_partition->inside_extended = space.inside_extended;
    s.m_partition->type = space.inside_extended ? TYPE_LOGICAL : TYPE_PRIMARY;
    s.m_partition->sector_size = space.sector_size;
    if (copied.sector_usage_known()) {
        const Byte_Value fsBytes = (copied.sectors_used + copied.sectors_unused) * copied.sector_size;
        const Byte_Value unusedBytes = copied.sectors_unused * copied.sector_size;
        s.m_partition->set_sector_usage((fsBytes + space.sector_size - 1) / space.sector_size, (unusedBytes + space.sector_size - 1) / space.sector_size);
    } else {
        s.m_partition->set_sector_usage(-1, -1);
    }
    return s;
}

bool Sizing::allows(const Choice &c) const
{
    const auto inside = [](const Range &range, long long value) { return value >= range.min && value <= range.max; };
    // Each value is rounded to MiB on its own, so the sum may be off by one
    return (fixedStart ? c.before == before.value : inside(before, c.before)) && inside(size, c.size) && inside(after, c.after)
        && std::llabs(c.before + c.size + c.after - total) <= 1;
}

bool Sizing::changes(const Choice &c) const
{
    return c.before != m_origBefore || c.size != m_origSize || c.after != m_origAfter;
}

const Partition &Sizing::result(const Choice &c)
{
    Partition &p = *m_partition;
    const Sector mebibyte = MEBIBYTE / p.sector_size;
    const Sector oldSize = p.get_sector_length();
    const Sector end = m_start + m_length - 1;

    if (m_origBefore != c.before)
        p.sector_start = m_start + c.before * mebibyte;
    if (m_origAfter != c.after)
        p.sector_end = p.sector_start + c.size * mebibyte - 1;

    // MiB are coarser than sectors: stay inside, and take in what is left over below 1 MiB
    p.sector_start = std::max(p.sector_start, m_start);
    p.sector_end = std::min(p.sector_end, end);
    if (p.sector_start - m_start < mebibyte)
        p.sector_start = m_start;
    if (end - p.sector_end < mebibyte)
        p.sector_end = end;

    p.alignment = c.alignment;
    if (c.alignment == ALIGN_MEBIBYTE) {
        // Rounding would take from the size that was asked for: add 1 MiB where there is space
        const Sector length = p.sector_end - p.sector_start + 1;
        if ((p.sector_start % mebibyte > 0 || (p.sector_end + 1) % mebibyte > 0) && length + mebibyte < m_length)
            p.sector_end += mebibyte;
    }
    p.free_space_before = c.before * mebibyte;
    if (m_origBefore == c.before)
        p.strict_start = true;

    snap(m_device, p);

    if (p.sector_usage_known()) {
        const Sector newSize = p.get_sector_length();
        if (oldSize == newSize) // only moved or copied: the file system stays the same
            p.set_sector_usage(p.sectors_used + p.sectors_unused, p.sectors_unused);
        else // it will fill the partition
            p.set_sector_usage(newSize, newSize - p.sectors_used);
    }
    if (m_paste) {
        p.status = STAT_COPY;
        GParted_Core::compose_partition_flags(p, m_device.disktype);
    }
    return p;
}

const Partition &Sizing::created(const Choice &c, PartitionType type, FSType fstype, int number, const Glib::ustring &name, const Glib::ustring &label)
{
    Partition &p = *m_partition;
    const Sector mebibyte = MEBIBYTE / p.sector_size;
    Sector start = m_start + c.before * mebibyte;
    Sector end = start + c.size * mebibyte - 1;
    start = std::max(start, p.sector_start);
    end = std::min(end, p.sector_end);
    if (start - p.sector_start < mebibyte)
        start = p.sector_start;
    if (p.sector_end - end < mebibyte)
        end = p.sector_end;

    const Glib::ustring devicePath = p.device_path;
    const Sector sectorSize = p.sector_size;
    const bool insideExtended = p.inside_extended;
    p.Reset();
    p.Set(devicePath, Glib::ustring::compose(_("New Partition #%1"), number), number, type, fstype, start, end, sectorSize, insideExtended, false);
    p.status = STAT_NEW;
    p.name = Utils::trim(name);
    p.set_filesystem_label(Utils::trim(label));

    p.alignment = c.alignment;
    if (c.alignment == ALIGN_MEBIBYTE) {
        const Sector diff = mebibyte - (p.sector_end + 1) % mebibyte;
        if (diff && p.sector_start % mebibyte > 0 && p.sector_end - m_start + 1 + diff < m_length)
            p.sector_end += diff;
    }
    GParted_Core::compose_partition_flags(p, m_device.disktype);
    p.free_space_before = c.before * mebibyte;

    if (p.type == TYPE_EXTENDED) {
        auto *space = new Partition;
        space->Set_Unallocated(p.device_path, p.sector_start, p.sector_end, p.sector_size, true);
        p.logicals.push_back_adopt(space);
    }
    snap(m_device, p);
    return p;
}

void Sizing::snap(const Device &device, Partition &partition)
{
    if (partition.alignment == ALIGN_CYLINDER)
        snapToCylinder(device, partition);
    else if (partition.alignment == ALIGN_MEBIBYTE)
        snapToMebibyte(device, partition);
}

// The next two are as in GParted.

void Sizing::snapToCylinder(const Device& device, Partition& partition)
{
    Sector diff = 0;

    // Determine if partition size is less than half a disk cylinder.
    bool less_than_half_cylinder = false;
    if (partition.sector_end - partition.sector_start < device.cylsize / 2)
        less_than_half_cylinder = true;

    if (partition.type         == TYPE_LOGICAL   ||
        partition.sector_start == device.sectors   )
    {
        // Must account the relative offset between:
        // (A) the Extended Boot Record sector and the next track of the
        //     logical partition (usually 63 sectors), and
        // (B) the Master Boot Record sector and the next track of the first
        //     primary partition.
        diff = (partition.sector_start - device.sectors) % device.cylsize;
    }
    else if (partition.sector_start == 34)
    {
        // (C) the GUID Partition Table (GPT) and the start of the data
        //     partition at sector 34.
        diff = (partition.sector_start - 34) % device.cylsize;
    }
    else
    {
        diff = partition.sector_start % device.cylsize;
    }
    if (diff && ! partition.strict_start)
    {
        if (diff < device.cylsize / 2 || less_than_half_cylinder)
            partition.sector_start -= diff;
        else
            partition.sector_start += device.cylsize - diff;
    }

    diff = (partition.sector_end + 1) % device.cylsize;
    if (diff)
    {
        if (diff < device.cylsize / 2 && ! less_than_half_cylinder)
            partition.sector_end -= diff;
        else
            partition.sector_end += device.cylsize - diff;
    }
}

void Sizing::snapToMebibyte(const Device& device, Partition& partition)
{
    Sector diff = 0;
    if (partition.sector_start < 2 || partition.type == TYPE_LOGICAL)
    {
        // Must account the relative offset between:
        // (A) the Master Boot Record sector and the first primary/extended partition, and
        // (B) the Extended Boot Record sector and the logical partition.

        // If moving the starting sector and no preceding space then add minimum
        // space to force alignment to next mebibyte.
        if (! partition.strict_start && partition.free_space_before == 0)
        {
            // Unless specifically told otherwise, the Linux kernel considers extended
            // boot records to be two sectors long, in order to "leave room for LILO".
            partition.sector_start += 2;
        }
    }

    // Calculate difference offset from Mebibyte boundary.
    diff = Sector(partition.sector_start % (MEBIBYTE / partition.sector_size));

    // Align start sector only if permitted to change start sector.
    if (diff && (! partition.strict_start                                      ||
                (partition.strict_start && (partition.status == STAT_NEW  ||
                                            partition.status == STAT_COPY   ))   ))
    {
        partition.sector_start += MEBIBYTE / partition.sector_size - diff;

        // If this is an extended partition then check to see if sufficient space is
        // available for any following logical partition Extended Boot Record.
        if (partition.type == TYPE_EXTENDED)
        {
            // If there is logical partition that starts less than 2 sectors from
            // the start of this partition, then reserve a mebibyte for the EBR.
            int index_extended = find_extended_partition(device.partitions);
            if (index_extended >= 0)
            {
                for (unsigned int i = 0; i < device.partitions[index_extended].logicals.size(); i++)
                {
                    if (device.partitions[index_extended].logicals[i].type == TYPE_LOGICAL &&
                        // Unless specifically told otherwise, the Linux kernel considers extended
                        // boot records to be two sectors long, in order to "leave room for LILO".
                        device.partitions[index_extended].logicals[i].sector_start
                                                              - partition.sector_start < 2   )
                    {
                        partition.sector_start -= MEBIBYTE / partition.sector_size;
                    }
                }
            }
        }
    }

    // Align end sector.
    diff = (partition.sector_end + 1) % (MEBIBYTE / partition.sector_size);
    if (diff)
        partition.sector_end -= diff;

    // If this is a logical partition not at end of drive then check to see if space
    // is required for a following logical partition Extended Boot Record.
    if (partition.type == TYPE_LOGICAL)
    {
        // If there is a following logical partition that starts less than 2 sectors
        // from the end of this partition, then reserve at least a mebibyte for the EBR.
        int index_extended = find_extended_partition(device.partitions);
        if (index_extended >= 0)
        {
            for (unsigned int i = 0; i < device.partitions[index_extended].logicals.size(); i++)
            {
                if (device.partitions[index_extended].logicals[i].type         == TYPE_LOGICAL         &&
                    device.partitions[index_extended].logicals[i].sector_start  > partition.sector_end &&
                    // Unless specifically told otherwise, the Linux kernel considers extended
                    // boot records to be two sectors long, in order to "leave room for LILO".
                    device.partitions[index_extended].logicals[i].sector_start
                                                                            - partition.sector_end < 2   )
                {
                    partition.sector_end -= MEBIBYTE / partition.sector_size;
                }
            }
        }

        // If the logical partition end is beyond the end of the extended partition
        // then reduce logical partition end by a mebibyte to address the overlap.
        if (index_extended        != -1                                           &&
            partition.sector_end   > device.partitions[index_extended].sector_end   )
        {
            partition.sector_end -= MEBIBYTE / partition.sector_size;
        }
    }

    // If this is a primary or an extended partition and the partition overlaps
    // the start of the next primary or extended partition then subtract a
    // mebibyte from the end of the partition to address the overlap.
    if (partition.type == TYPE_PRIMARY || partition.type == TYPE_EXTENDED)
    {
        for (unsigned int i = 0; i < device.partitions.size(); i++)
        {
            if ((device.partitions[i].type == TYPE_PRIMARY ||
                 device.partitions[i].type == TYPE_EXTENDED  )                      &&
                 // For a change to an existing partition, (e.g., move or resize)
                 // skip comparing to original partition and only compare to
                 // other existing partitions.
                partition.status           == STAT_REAL                             &&
                partition.partition_number != device.partitions[i].partition_number &&
                device.partitions[i].sector_start  > partition.sector_start         &&
                device.partitions[i].sector_start <= partition.sector_end             )
            {
                partition.sector_end -= MEBIBYTE / partition.sector_size;
            }
        }
    }

    // If this is an extended partition then check to see if the end of the
    // extended partition encompasses the end of the last logical partition.
    if (partition.type == TYPE_EXTENDED)
    {
        // If there is logical partition that has an end sector beyond the
        // end of the extended partition, then set the extended partition
        // end sector to be the same as the end of the logical partition.
        for (unsigned int i = 0; i < partition.logicals.size(); i++)
        {
            if (partition.logicals[i].type       == TYPE_LOGICAL         &&
                partition.logicals[i].sector_end  > partition.sector_end   )
            {
                partition.sector_end = partition.logicals[i].sector_end;
            }
        }
    }

    // If this is a GPT partition table and the partition ends less than 34 sectors
    // from the end of the device, then reserve at least a mebibyte for the backup
    // partition table.
    if (device.disktype == "gpt" && device.length - partition.sector_end < 34)
        partition.sector_end -= MEBIBYTE / partition.sector_size;
}
