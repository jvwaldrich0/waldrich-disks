// SPDX-License-Identifier: GPL-2.0-or-later
// Ported from Win_GParted, Dialog_Partition_Info and others of GParted,
// (C) Bart Hakvoort, Curtis Gedak, Mike Fleetwood and others.
#include "session.h"

#include "FileSystem.h"
#include "LUKS_Info.h"
#include "LVM2_PV_Info.h"
#include "Mount_Info.h"
#include "OperationChangeUUID.h"
#include "OperationCheck.h"
#include "OperationCopy.h"
#include "OperationCreate.h"
#include "OperationDelete.h"
#include "OperationFormat.h"
#include "OperationLabelFileSystem.h"
#include "OperationNamePartition.h"
#include "OperationResizeMove.h"
#include "PartitionLUKS.h"
#include "PasswordRAMStore.h"
#include "btrfs.h"
#include "progress.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <glibmm/miscutils.h>
#include <glibmm/shell.h>

using namespace GParted;

// Names that don't change with the language.
static const std::pair<FSType, const char *> KEYS[] = {
    {FS_UNALLOCATED, "unallocated"}, {FS_UNKNOWN, "unknown"}, {FS_UNFORMATTED, "unformatted"}, {FS_CLEARED, "cleared"}, {FS_OTHER, "other"},
    {FS_EXTENDED, "extended"}, {FS_BCACHEFS, "bcachefs"}, {FS_BTRFS, "btrfs"}, {FS_EXFAT, "exfat"}, {FS_EXT2, "ext2"}, {FS_EXT3, "ext3"},
    {FS_EXT4, "ext4"}, {FS_F2FS, "f2fs"}, {FS_FAT16, "fat16"}, {FS_FAT32, "fat32"}, {FS_HFS, "hfs"}, {FS_HFSPLUS, "hfs+"}, {FS_JFS, "jfs"},
    {FS_LINUX_SWAP, "swap"}, {FS_LUKS, "luks"}, {FS_LVM2_PV, "lvm"}, {FS_MINIX, "minix"}, {FS_NILFS2, "nilfs2"}, {FS_NTFS, "ntfs"},
    {FS_REISER4, "reiser4"}, {FS_REISERFS, "reiserfs"}, {FS_UDF, "udf"}, {FS_XFS, "xfs"}, {FS_APFS, "apfs"}, {FS_ATARAID, "ataraid"},
    {FS_BCACHE, "bcache"}, {FS_BITLOCKER, "bitlocker"}, {FS_GRUB2_CORE_IMG, "grub"}, {FS_ISO9660, "iso9660"}, {FS_JBD, "jbd"},
    {FS_LINUX_SWRAID, "raid"}, {FS_LINUX_SWSUSPEND, "suspend"}, {FS_REFS, "refs"}, {FS_UFS, "ufs"}, {FS_ZFS, "zfs"}};

static QString key(FSType type)
{
    for (const auto &[value, name] : KEYS)
        if (value == type)
            return QLatin1StringView(name);
    return QStringLiteral("unknown");
}

static FSType fromKey(const QString &text)
{
    for (const auto &[value, name] : KEYS)
        if (text == QLatin1StringView(name))
            return value;
    return FS_UNSUPPORTED;
}

static const char *typeKey(PartitionType type)
{
    switch (type) {
    case TYPE_PRIMARY: return "primary";
    case TYPE_LOGICAL: return "logical";
    case TYPE_EXTENDED: return "extended";
    case TYPE_UNALLOCATED: return "unallocated";
    default: return "unpartitioned";
    }
}

static QJsonArray list(const std::vector<Glib::ustring> &texts)
{
    QJsonArray array;
    for (const Glib::ustring &text : texts)
        array.append(q(text));
    return array;
}

static Glib::ustring counted(const char *one, const char *many, int count)
{
    return Glib::ustring::compose(ngettext(one, many, count), count);
}

static bool isOpenLuks(const Partition &partition)
{
    return partition.fstype == FS_LUKS && partition.busy;
}

static QJsonObject range(const Sizing::Range &range)
{
    return {{"min", range.min}, {"max", range.max}, {"value", range.value}};
}

static QJsonObject sizingJson(const Sizing &s)
{
    return {{"before", range(s.before)}, {"size", range(s.size)}, {"after", range(s.after)}, {"total", s.total},
            {"used", s.used}, {"usedStart", s.usedStart}, {"fixedStart", s.fixedStart}};
}

static Sizing::Choice choice(const QJsonObject &command)
{
    Sizing::Choice c;
    c.before = command[u"before"].toInteger(-1);
    c.size = command[u"size"].toInteger(-1);
    c.after = command[u"after"].toInteger(-1);
    const QString align = command[u"align"].toString();
    c.alignment = align == u"cylinder" ? ALIGN_CYLINDER : align == u"none" ? ALIGN_STRICT : ALIGN_MEBIBYTE;
    return c;
}

Session::Session(Wire &wire, const std::vector<Glib::ustring> &paths)
    : m_wire(wire)
{
    m_core.set_user_devices(paths);
    GParted_Core::exception_prompt = [this](const PedException &e) {
        static const std::pair<int, const char *> OPTIONS[] = {
            {PED_EXCEPTION_FIX, N_("Fix")}, {PED_EXCEPTION_YES, N_("Yes")}, {PED_EXCEPTION_OK, N_("Ok")}, {PED_EXCEPTION_RETRY, N_("Retry")},
            {PED_EXCEPTION_NO, N_("No")}, {PED_EXCEPTION_CANCEL, N_("Cancel")}, {PED_EXCEPTION_IGNORE, N_("Ignore")}};
        const char *title = _("Libparted unknown exception");
        const char *kind = "error";
        switch (e.type) {
        case PED_EXCEPTION_INFORMATION: title = _("Libparted Information"); kind = "info"; break;
        case PED_EXCEPTION_WARNING: title = _("Libparted Warning"); kind = "warning"; break;
        case PED_EXCEPTION_ERROR: title = _("Libparted Error"); break;
        case PED_EXCEPTION_FATAL: title = _("Libparted Fatal"); break;
        case PED_EXCEPTION_BUG: title = _("Libparted Bug"); break;
        case PED_EXCEPTION_NO_FEATURE: title = _("Libparted Unsupported Feature"); break;
        }
        QJsonArray buttons;
        for (const auto &[option, text] : OPTIONS)
            if (e.options & option)
                buttons.append(QJsonObject{{"id", QString::number(option)}, {"label", QString::fromUtf8(_(text))}});
        const QString answer = m_wire.ask({{"kind", QLatin1StringView(kind)}, {"title", QString::fromUtf8(title)},
                                           {"text", QString::fromUtf8(e.message)}, {"buttons", buttons}});
        return answer.isEmpty() ? PED_EXCEPTION_UNHANDLED : PedExceptionOption(answer.toInt());
    };
}

void Session::handle(const QJsonObject &command)
{
    const QString verb = command[u"do"].toString();
    const auto deviceIndex = [&] {
        const Glib::ustring path = u(command[u"device"].toString());
        const auto found = std::find_if(m_devices.begin(), m_devices.end(), [&](const Device &d) { return d.get_path() == path; });
        return size_t(found - m_devices.begin());
    };

    if (verb == u"hello")
        return hello();
    if (verb == u"refresh")
        return refresh();
    if (verb == u"rescan") {
        GParted_Core::find_supported_core();
        m_core.find_supported_filesystems();
        sendSupport();
        return rebuild();
    }
    if (verb == u"undo")
        return undo();
    if (verb == u"clear") {
        m_operations.clear();
        m_newCount = 1;
        return rebuild();
    }
    if (verb == u"apply")
        return apply();
    if (verb == u"tables")
        return deviceIndex() < m_devices.size() ? tables(command, deviceIndex()) : void();

    // The others are about one partition, and only what is allowed for it
    Target target;
    if (!locate(command, target)) {
        m_wire.send("reply", {{"seq", command[u"seq"]}, {"error", "stale"}});
        return rebuild();
    }
    const Actions can = actions(target);
    if (verb == u"plan" && (can.create || can.resize || can.paste))
        plan(command, target);
    else if (verb == u"create" && can.create)
        create(command, target);
    else if (verb == u"resize" && can.resize)
        resize(command, target);
    else if (verb == u"copy" && can.copy) {
        m_copied.reset(target.partition->clone());
        rebuild();
    } else if (verb == u"paste" && can.paste)
        paste(command, target);
    else if (verb == u"delete" && can.remove)
        remove(target);
    else if (verb == u"format" && can.format)
        format(command, target);
    else if (verb == u"check" && can.check)
        check(target);
    else if (verb == u"label" && can.label)
        label(command, target);
    else if (verb == u"name" && can.name)
        name(command, target);
    else if (verb == u"uuid" && can.uuid)
        uuid(target);
    else if (verb == u"flags" && can.flags)
        flags(command, target);
    else if (verb == u"crypt" && can.crypt)
        toggleCrypt(target);
    else if (verb == u"busy" && can.busy)
        toggleBusy(target);
    else if (verb == u"mount" && can.mount)
        mount(command, target);
    else
        m_wire.send("reply", {{"seq", command[u"seq"]}, {"error", "refused"}});
}

void Session::hello()
{
    m_wire.send("hello", {{"engine", QStringLiteral(APP_VERSION)}, {"details", q(GParted_Core::get_version_and_config_string())}, {"root", getuid() == 0}});
    sendSupport();
    refresh();
}

void Session::refresh()
{
    m_wire.busy(_("Scanning all devices..."), [this] { m_core.set_devices(m_devices); }, [this] { return m_core.get_thread_status_message(); });
    // Operations of a disk that was taken out
    std::erase_if(m_operations, [this](const std::unique_ptr<Operation> &operation) {
        return std::find(m_devices.begin(), m_devices.end(), operation->m_device) == m_devices.end();
    });
    rebuild();
}

void Session::rebuild()
{
    m_shown = m_devices;
    for (Device &device : m_shown) {
        for (const auto &operation : m_operations)
            if (operation->m_device == device)
                operation->apply_to_visual(device.partitions);
        const auto follow = [this](const Partition &partition) {
            if (m_copied && partition.get_path() == m_copied->get_path())
                m_copied.reset(partition.clone());
        };
        for (size_t i = 0; i < device.partitions.size(); ++i) {
            follow(device.partitions[i]);
            if (device.partitions[i].type == TYPE_EXTENDED)
                for (size_t j = 0; j < device.partitions[i].logicals.size(); ++j)
                    follow(device.partitions[i].logicals[j]);
        }
    }
    ++m_revision;

    QJsonArray devices, operations;
    for (size_t i = 0; i < m_shown.size(); ++i)
        devices.append(deviceJson(i));
    for (const auto &operation : m_operations)
        operations.append(QJsonObject{{"text", q(operation->m_description)}, {"type", int(operation->m_type)}, {"device", q(operation->m_device.get_path())}});
    m_wire.send("state", {{"revision", m_revision}, {"devices", devices}, {"operations", operations},
                          {"copied", m_copied ? QJsonValue(q(m_copied->get_path())) : QJsonValue()}});
}

static Glib::ustring firstLine(const std::string &path)
{
    std::ifstream file(path);
    std::string line;
    std::getline(file, line);
    return line;
}

QJsonObject Session::deviceJson(size_t index) const
{
    const Device &d = m_shown[index];
    QJsonArray partitions;
    for (int i = 0; i < int(d.partitions.size()); ++i) {
        QJsonObject partition = partitionJson(index, d.partitions[i], {i});
        if (d.partitions[i].type == TYPE_EXTENDED) {
            QJsonArray logicals;
            for (int j = 0; j < int(d.partitions[i].logicals.size()); ++j)
                logicals.append(partitionJson(index, d.partitions[i].logicals[j], {i, j}));
            partition[u"logicals"] = logicals;
        }
        partitions.append(partition);
    }
    const std::string sys = "/sys/block/" + std::string(Glib::path_get_basename(d.get_path())) + "/";
    char *link = g_file_read_link(sys.substr(0, sys.size() - 1).c_str(), nullptr); // goes through the bus that it is on
    const bool removable = firstLine(sys + "removable") == "1" || (link && strstr(link, "/usb"));
    g_free(link);
    return {{"path", q(d.get_path())}, {"model", q(d.model)}, {"serial", q(d.serial_number)}, {"table", q(d.disktype)},
            {"size", d.length * d.sector_size}, {"length", d.length}, {"sectorSize", d.sector_size}, {"heads", d.heads},
            {"sectors", d.sectors}, {"cylinders", d.cylinders}, {"readonly", d.readonly},
            {"nameLength", d.partition_naming_supported() ? d.get_max_partition_name_length() : 0},
            {"kind", removable ? "usb" : firstLine(sys + "queue/rotational") == "1" ? "disk" : "flash"},
            {"partitions", partitions}};
}

static Glib::ustring statusText(const Partition &partition, const Glib::ustring &vg)
{
    const FSType fs = partition.fstype;
    const bool switched = fs == FS_LINUX_SWAP || fs == FS_LINUX_SWRAID || fs == FS_ATARAID || fs == FS_BCACHE || fs == FS_JBD;
    if (fs == FS_UNALLOCATED || partition.status == STAT_NEW)
        return "";
    if (partition.busy) {
        if (partition.type == TYPE_EXTENDED)
            return _("Busy (At least one logical partition is mounted)");
        if (switched || fs == FS_LVM2_PV)
            return _("Active");
        if (fs == FS_LUKS)
            return _("Open");
        if (!partition.get_mountpoints().empty())
            return Glib::ustring::compose(_("Mounted on %1"), Glib::build_path(", ", partition.get_mountpoints()));
        return "";
    }
    if (partition.type == TYPE_EXTENDED)
        return _("Not busy (There are no mounted logical partitions)");
    if (switched)
        return _("Not active");
    if (fs == FS_LUKS)
        return _("Closed");
    if (fs == FS_LVM2_PV)
        return vg.empty() ? _("Not active (Not a member of any volume group)") : LVM2_PV_Info::is_vg_exported(vg) ? _("Not active and exported") : _("Not active");
    return _("Not mounted");
}

QJsonObject Session::partitionJson(size_t device, const Partition &p, const QJsonArray &index) const
{
    const Partition &fs = p.get_filesystem_partition();
    const auto bytes = [&](Sector sectors) { return sectors < 0 ? -1 : sectors * p.sector_size; };
    const Glib::ustring vg = fs.fstype == FS_LVM2_PV ? LVM2_PV_Info::get_vg_name(fs.get_path()) : Glib::ustring();

    std::vector<Glib::ustring> members;
    if (p.status == STAT_REAL && fs.fstype == FS_BTRFS)
        members = btrfs::get_members(fs.get_path());
    else if (!vg.empty())
        members = LVM2_PV_Info::get_vg_members(vg);

    const Actions a = actions({device, &p});
    QJsonArray can;
    const std::pair<const char *, bool> all[] = {{"new", a.create}, {"delete", a.remove}, {"resize", a.resize}, {"copy", a.copy}, {"paste", a.paste},
        {"format", a.format}, {"crypt", a.crypt}, {"busy", a.busy && !a.mount}, {"mount", a.mount}, {"name", a.name}, {"flags", a.flags}, {"check", a.check},
        {"label", a.label}, {"uuid", a.uuid}};
    for (const auto &[action, allowed] : all)
        if (allowed)
            can.append(QLatin1StringView(action));

    return {{"index", index}, {"path", q(p.get_path())}, {"type", QLatin1StringView(typeKey(p.type))}, {"typeText", q(Partition::get_partition_type_string(p.type))},
            {"fresh", p.status != STAT_REAL}, {"fs", key(fs.fstype)}, {"fsText", q(p.get_filesystem_string())}, {"name", q(p.name)},
            {"label", q(fs.get_filesystem_label())}, {"uuid", q(fs.uuid)}, {"labelLength", Utils::get_filesystem_label_maxlength(fs.fstype)},
            {"start", p.sector_start}, {"end", p.sector_end}, {"sectors", p.get_sector_length()}, {"size", p.get_byte_length()},
            {"used", bytes(p.sector_usage_known() ? p.get_sectors_used() : -1)}, {"unused", bytes(p.sector_usage_known() ? p.get_sectors_unused() : -1)},
            {"lost", bytes(p.sector_usage_known() ? p.get_sectors_unallocated() : 0)},
            {"flags", list(p.get_flags())}, {"mountpoints", list(fs.fstype == FS_LVM2_PV ? std::vector<Glib::ustring>() : fs.get_mountpoints())},
            {"busy", fs.busy}, {"encrypted", p.fstype == FS_LUKS}, {"open", isOpenLuks(p)}, {"luksPath", isOpenLuks(p) ? q(p.get_mountpoint()) : QString()},
            {"luksUuid", p.fstype == FS_LUKS ? q(p.uuid) : QString()}, {"status", q(statusText(fs, vg))}, {"messages", list(p.get_messages())},
            {"group", q(vg)}, {"members", list(members)}, {"volumes", list(vg.empty() ? std::vector<Glib::ustring>() : LVM2_PV_Info::get_vg_lvs(vg))},
            {"can", can}, {"busyText", q(a.busyText)}, {"cryptText", q(a.cryptText)}};
}

void Session::sendSupport()
{
    QJsonArray systems;
    const auto add = [&](const FS &fs) {
        systems.append(QJsonObject{{"fs", key(fs.fstype)}, {"name", q(Utils::get_filesystem_string(fs.fstype))}, {"create", bool(fs.create)},
            {"grow", bool(fs.grow)}, {"onlineGrow", bool(fs.online_grow)}, {"shrink", bool(fs.shrink)}, {"onlineShrink", bool(fs.online_shrink)},
            {"move", bool(fs.move)}, {"copy", bool(fs.copy)}, {"check", bool(fs.check)}, {"label", bool(fs.write_label)},
            {"onlineLabel", bool(fs.online_write_label)}, {"uuid", bool(fs.write_uuid)}, {"software", q(Utils::get_filesystem_software(fs.fstype))}});
    };
    for (const FS &fs : m_core.get_filesystems())
        if (GParted_Core::supported_filesystem(fs.fstype))
            add(fs);
    for (const FS &fs : m_core.get_filesystems())
        if (fs.fstype == FS_OTHER)
            add(fs);
    FS cleared(FS_CLEARED);
    cleared.create = FS::GPARTED;
    add(cleared);
    m_wire.send("support", {{"systems", systems}});
}

bool Session::locate(const QJsonObject &command, Target &target) const
{
    if (command[u"revision"].toInt() != m_revision)
        return false;
    const Glib::ustring path = u(command[u"device"].toString());
    while (target.device < m_shown.size() && m_shown[target.device].get_path() != path)
        ++target.device;
    if (target.device == m_shown.size())
        return false;
    const PartitionVector *partitions = &m_shown[target.device].partitions;
    for (const QJsonValue &value : command[u"partition"].toArray()) {
        const int i = value.toInt(-1);
        if (i < 0 || i >= int(partitions->size()))
            return false;
        target.partition = &(*partitions)[i];
        partitions = &target.partition->logicals;
    }
    return target.partition;
}

// Win_GParted::set_valid_operations()
Session::Actions Session::actions(const Target &target) const
{
    Actions can;
    const Device &device = m_devices[target.device];
    const Partition &p = *target.partition;
    const Partition &fs = p.get_filesystem_partition();
    const FS &fsCan = m_core.get_fs(fs.fstype);
    const FS &luksCan = m_core.get_fs(FS_LUKS);
    const bool real = p.status == STAT_REAL;
    const bool closedLuks = p.fstype == FS_LUKS && !p.busy;

    if (p.fstype == FS_LUKS)
        can.cryptText = GParted_Core::get_filesystem_object(FS_LUKS)->get_custom_text(p.busy ? CTEXT_DEACTIVATE_FILESYSTEM : CTEXT_ACTIVATE_FILESYSTEM);
    if (!closedLuks) {
        const CUSTOM_TEXT text = fs.busy ? CTEXT_DEACTIVATE_FILESYSTEM : CTEXT_ACTIVATE_FILESYSTEM;
        const FileSystem *object = GParted_Core::get_filesystem_object(fs.fstype);
        can.busyText = object ? object->get_custom_text(text) : FileSystem::get_generic_text(text);
    }

    can.crypt = real && p.fstype == FS_LUKS && !fs.busy;

    const bool noMount = fs.fstype == FS_LVM2_PV || fs.fstype == FS_LINUX_SWRAID || fs.fstype == FS_ATARAID || fs.fstype == FS_LUKS || fs.fstype == FS_BCACHE || fs.fstype == FS_JBD;
    if (real && p.type != TYPE_EXTENDED && !noMount && (fs.busy || !fs.get_mountpoints().empty() || fs.fstype == FS_LINUX_SWAP))
        can.busy = true;
    // For LVM the mount point is the name of the volume group
    if (real && fs.fstype == FS_LVM2_PV && (fs.busy || !fs.get_mountpoints().empty()))
        can.busy = true;

    const bool inTable = p.type == TYPE_PRIMARY || p.type == TYPE_LOGICAL || p.type == TYPE_EXTENDED;
    can.name = real && inTable && device.partition_naming_supported();
    can.flags = real && inTable;

    if (!device.readonly && fs.busy) {
        if (p.fstype != FS_LUKS && (fsCan.online_grow || fsCan.online_shrink))
            can.resize = true;
        if (isOpenLuks(p) && ((luksCan.online_grow && fsCan.online_grow) || (luksCan.online_shrink && fsCan.online_shrink)))
            can.resize = true;
        if (p.type == TYPE_EXTENDED)
            can.resize = true;
    }
    if (fs.busy && real && fsCan.online_write_label)
        can.label = true;
    if (fs.busy)
        return can;

    if (p.fstype == FS_UNALLOCATED)
        can.create = true;
    if (p.type == TYPE_UNALLOCATED) {
        can.paste = pasteFits(target);
        return can;
    }
    if (p.type == TYPE_EXTENDED) {
        can.remove = p.logicals.size() == 1 && p.logicals.back().type == TYPE_UNALLOCATED;
        can.resize = !device.readonly;
        return can;
    }
    if (p.fstype == FS_UNALLOCATED)
        return can;

    can.format = true;
    can.remove = p.type != TYPE_UNPARTITIONED && !p.busy;
    if (!device.readonly) {
        if (p.fstype != FS_LUKS && (fsCan.grow || fsCan.shrink || fsCan.move))
            can.resize = true;
        if (closedLuks && (luksCan.grow || luksCan.move))
            can.resize = true;
        if (isOpenLuks(p) && ((luksCan.online_grow && fsCan.grow) || (luksCan.online_shrink && fsCan.shrink)))
            can.resize = true;
    }
    can.copy = real && fs.fstype != FS_LUKS && fsCan.copy;
    if (real && fsCan.write_label)
        can.label = true;
    can.uuid = real && fsCan.write_uuid;
    can.mount = can.busy && fs.fstype != FS_LVM2_PV && fs.fstype != FS_LUKS && !fs.get_mountpoints().empty();
    can.paste = m_copied && real && m_copied->get_filesystem_partition().get_byte_length() <= fs.get_byte_length() && *m_copied != p;
    can.check = real && fsCan.check;
    return can;
}

bool Session::pasteFits(const Target &target) const
{
    const Device &device = m_devices[target.device];
    const Partition &space = *target.partition;
    if (!m_copied || device.readonly || m_copied->fstype == FS_LUKS)
        return false;
    const Partition &copied = m_copied->get_filesystem_partition();
    Byte_Value needed = copied.fstype == FS_XFS ? copied.estimated_min_size() * copied.sector_size : copied.get_byte_length();
    // For the partition table or the Extended Boot Record in front
    if (space.inside_extended || space.sector_start < MEBIBYTE / space.sector_size)
        needed += MEBIBYTE;
    // For the Extended Boot Record of a logical partition that comes after
    if (space.inside_extended && space.sector_end < device.length - 2 * MEBIBYTE / device.sector_size)
        needed += MEBIBYTE;
    // For the copy of the partition table that GPT keeps at the end
    if (device.disktype == "gpt" && device.length - space.sector_end < MEBIBYTE / device.sector_size)
        needed += MEBIBYTE;
    return needed <= space.get_byte_length();
}

bool Session::withoutTable(const Target &target)
{
    const Partition &p = *target.partition;
    if (p.type != TYPE_UNPARTITIONED || p.fstype != FS_UNALLOCATED)
        return false;
    m_wire.tell("info", Glib::ustring::compose(_("No partition table found on device %1"), m_devices[target.device].get_path()),
                _("A partition table is required before partitions can be added."));
    return true;
}

bool Session::tooManyPrimaries(const Target &target)
{
    const Device &device = m_shown[target.device];
    int count = 0;
    for (size_t i = 0; i < device.partitions.size(); ++i)
        count += device.partitions[i].type == TYPE_PRIMARY || device.partitions[i].type == TYPE_EXTENDED;
    if (target.partition->inside_extended || count < device.max_prims)
        return false;
    m_wire.tell("error", counted("It is not possible to create more than %1 primary partition", "It is not possible to create more than %1 primary partitions", device.max_prims),
                _("If you want more partitions you should first create an extended partition. Such a partition can contain other partitions. Because an extended partition is also a primary partition it might be necessary to remove a primary partition first."));
    return true;
}

void Session::plan(const QJsonObject &command, const Target &target)
{
    const QString what = command[u"for"].toString();
    const Partition &p = *target.partition;
    const Device &device = m_shown[target.device];
    QJsonObject reply{{"seq", command[u"seq"]}};
    const Actions can = actions(target);

    if (what == u"create" && can.create) {
        if (withoutTable(target) || tooManyPrimaries(target))
            return m_wire.send("reply", reply);
        const bool extendable = device.disktype == "msdos" || device.disktype == "dvh";
        QJsonArray types;
        if (extendable && p.inside_extended) {
            types.append("logical");
        } else {
            types.append("primary");
            if (extendable && find_extended_partition(device.partitions) < 0)
                types.append("extended");
        }
        QJsonArray systems;
        const auto add = [&](FSType type, bool allowed) {
            QJsonObject entry = sizingJson(Sizing::create(device, p, type));
            entry[u"fs"] = key(type);
            entry[u"name"] = q(Utils::get_filesystem_string(type));
            entry[u"allowed"] = allowed;
            entry[u"labelLength"] = Utils::get_filesystem_label_maxlength(type);
            systems.append(entry);
        };
        for (const FS &fs : m_core.get_filesystems())
            if (GParted_Core::supported_filesystem(fs.fstype) && fs.fstype != FS_LUKS)
                add(fs.fstype, !device.readonly && fs.create && p.get_byte_length() >= GParted_Core::get_filesystem_limits(fs.fstype, p).min_size);
        add(FS_CLEARED, !device.readonly);
        add(FS_UNFORMATTED, true);
        add(FS_EXTENDED, types.contains("extended"));
        reply[u"types"] = types;
        reply[u"systems"] = systems;
        reply[u"nameLength"] = device.partition_naming_supported() ? device.get_max_partition_name_length() : 0;
        reply[u"align"] = device.disktype == "amiga" ? "cylinder" : "mebibyte";
    } else if (what == u"resize" && can.resize) {
        const Partition &fs = p.get_filesystem_partition();
        if (fs.busy && fs.fs_readonly) {
            m_wire.tell("info", Glib::ustring::compose(_("Unable to resize read-only file system %1"), p.get_path()),
                        Glib::ustring(_("The file system can not be resized while it is mounted read-only.")) + "\n" + _("Either unmount the file system or remount it read-write."));
            return m_wire.send("reply", reply);
        }
        reply[u"sizing"] = sizingJson(*resizing(target));
        reply[u"align"] = device.disktype == "amiga" ? "cylinder" : "mebibyte";
    } else if (what == u"paste" && can.paste && p.type == TYPE_UNALLOCATED) {
        if (tooManyPrimaries(target))
            return m_wire.send("reply", reply);
        reply[u"sizing"] = sizingJson(*pasting(target));
        reply[u"align"] = device.disktype == "amiga" ? "cylinder" : "mebibyte";
    }
    m_wire.send("reply", reply);
}

void Session::create(const QJsonObject &command, const Target &target)
{
    if (withoutTable(target) || tooManyPrimaries(target))
        return;
    const Device &device = m_shown[target.device];
    const Partition &space = *target.partition;
    const QString typeName = command[u"type"].toString();
    const PartitionType type = typeName == u"extended" ? TYPE_EXTENDED : typeName == u"logical" ? TYPE_LOGICAL : TYPE_PRIMARY;
    const FSType fs = type == TYPE_EXTENDED ? FS_EXTENDED : fromKey(command[u"fs"].toString());
    const bool extendable = device.disktype == "msdos" || device.disktype == "dvh";
    const bool typeAllowed = type == TYPE_LOGICAL ? space.inside_extended : !space.inside_extended && (type == TYPE_PRIMARY || (extendable && find_extended_partition(device.partitions) < 0));
    const bool fsAllowed = fs == FS_EXTENDED || fs == FS_UNFORMATTED || (!device.readonly && (fs == FS_CLEARED || (fs != FS_LUKS && GParted_Core::supported_filesystem(fs) && m_core.get_fs(fs).create)));
    Sizing sizing = Sizing::create(device, space, fs);
    if (!typeAllowed || !fsAllowed || !sizing.allows(choice(command)))
        return m_wire.tell("error", _("Could not add this operation to the list"));
    const Glib::ustring partitionName = device.partition_naming_supported() ? u(command[u"name"].toString()).substr(0, device.get_max_partition_name_length()) : Glib::ustring();
    const Partition &created = sizing.created(choice(command), type, fs, m_newCount, partitionName, u(command[u"label"].toString()).substr(0, Utils::get_filesystem_label_maxlength(fs)));
    m_newCount++;
    add(std::make_unique<OperationCreate>(m_devices[target.device], space, created));
    rebuild();
}

std::unique_ptr<Sizing> Session::resizing(const Target &target) const
{
    const Device &device = m_shown[target.device];
    const Partition &p = *target.partition;
    const Partition &fsPartition = p.get_filesystem_partition();
    const PartitionVector *siblings = &device.partitions;
    if (p.type == TYPE_LOGICAL) {
        const int extended = find_extended_partition(device.partitions);
        if (extended >= 0)
            siblings = &device.partitions[extended].logicals;
    }
    FS fs = m_core.get_fs(fsPartition.fstype);
    FS_Limits limits = GParted_Core::get_filesystem_limits(fsPartition.fstype, fsPartition);
    std::unique_ptr<Partition> working;
    if (isOpenLuks(p)) {
        // As a plain partition with the same usage. An open mapping can't be moved.
        const auto &luks = static_cast<const PartitionLUKS &>(p);
        const FS &luksCan = m_core.get_fs(FS_LUKS);
        working.reset(luks.clone_as_plain());
        fs.move = FS::NONE;
        if (!luksCan.online_grow)
            fs.grow = fs.online_grow = FS::NONE;
        if (!luksCan.online_shrink)
            fs.shrink = fs.online_shrink = FS::NONE;
        const Byte_Value header = luks.get_header_size() * p.sector_size;
        limits.min_size = header + std::max(limits.min_size, MEBIBYTE); // GParted loses the header here, by the order of its operators
        if (limits.max_size > 0)
            limits.max_size += header;
    } else {
        working.reset(p.clone());
    }
    return std::make_unique<Sizing>(Sizing::resize(device, fs, limits, *working, *siblings));
}

void Session::resize(const QJsonObject &command, const Target &target)
{
    const Partition &p = *target.partition;
    const Partition &fs = p.get_filesystem_partition();
    if (fs.busy && fs.fs_readonly)
        return;
    const auto sizing = resizing(target);
    if (!sizing->allows(choice(command)))
        return m_wire.tell("error", _("Could not add this operation to the list"));
    if (!sizing->changes(choice(command)) || !passphraseForResize(p))
        return;
    std::unique_ptr<Partition> resized(p.clone());
    resized->resize(sizing->result(choice(command)));
    auto operation = std::make_unique<OperationResizeMove>(m_devices[target.device], p, *resized);
    if (p.status != STAT_NEW && p.sector_start != resized->sector_start && p.type != TYPE_EXTENDED)
        m_wire.tell("warning", _("Moving a partition might cause your operating system to fail to boot"),
                    Glib::ustring::compose(_("You have queued an operation to move the start sector of partition %1."), p.get_path())
                        + _("  Failure to boot is most likely to occur if you move the GNU/Linux partition containing /boot, or if you move the Windows system partition C:.") + "\n"
                        + _("You can learn how to repair the boot configuration in the GParted FAQ.") + "\nhttps://gparted.org/faq.php\n\n"
                        + _("Moving a partition might take a very long time to apply."));
    add(std::move(operation));
    rebuild();
}

bool Session::passphraseForResize(const Partition &partition)
{
    if (!isOpenLuks(partition))
        return true;
    // cryptsetup only asks for it when the kernel keeps the key where it can't be read back
    const LUKS_Mapping mapping = LUKS_Info::get_cache_entry(partition.get_path());
    if (mapping.name.empty() || mapping.key_loc == KEYLOC_DMCrypt || PasswordRAMStore::lookup(partition.uuid))
        return true;
    Glib::ustring message;
    while (true) {
        const QString answer = m_wire.ask({{"kind", "password"}, {"title", q(Glib::ustring::compose(_("LUKS Passphrase %1"), partition.get_path()))},
            {"text", q(Glib::ustring::compose(_("Enter LUKS passphrase to resize %1"), partition.get_path()))}, {"error", q(message)}});
        if (answer.isEmpty())
            return false;
        const std::string password = answer.toStdString();
        const Glib::ustring command = "cryptsetup luksOpen --test-passphrase " + Glib::shell_quote(partition.get_path()) + " "
            + Glib::shell_quote(Utils::generate_encryption_mapping_name(partition.get_path()));
        Glib::ustring output, error;
        bool success = false;
        m_wire.busy(Glib::ustring::compose(_("Opening encryption on %1"), partition.get_path()), [&] {
            success = !Utils::execute_command(command, password.c_str(), output, error);
        });
        if (success) {
            PasswordRAMStore::store(partition.uuid, password.c_str());
            return true;
        }
        message = _("LUKS encryption passphrase check failed");
    }
}

std::unique_ptr<Sizing> Session::pasting(const Target &target) const
{
    const Partition &copied = m_copied->get_filesystem_partition();
    std::unique_ptr<Partition> part(copied.clone());
    part->clear_messages();
    part->clear_mountpoints();
    part->name.clear();
    return std::make_unique<Sizing>(Sizing::paste(m_shown[target.device], m_core.get_fs(copied.fstype), GParted_Core::get_filesystem_limits(copied.fstype, copied), *target.partition, *part));
}

void Session::paste(const QJsonObject &command, const Target &target)
{
    if (withoutTable(target))
        return;
    if (target.partition->type != TYPE_UNALLOCATED)
        return pasteOver(target);
    if (tooManyPrimaries(target))
        return;
    const auto sizing = pasting(target);
    if (!sizing->allows(choice(command)))
        return m_wire.tell("error", _("Could not add this operation to the list"));
    auto operation = std::make_unique<OperationCopy>(m_devices[target.device], *target.partition, sizing->result(choice(command)), *m_copied);
    operation->get_partition_new().set_path(Glib::ustring::compose(_("Copy of %1"), operation->get_partition_copied().get_path()));
    add(std::move(operation));
    rebuild();
}

void Session::pasteOver(const Target &target)
{
    const Partition &p = *target.partition;
    const Partition &old = p.get_filesystem_partition();
    const Partition &copied = m_copied->get_filesystem_partition();
    const bool lvm = old.fstype == FS_LVM2_PV && !old.get_mountpoint().empty();
    if (lvm && !confirmLvm(OPERATION_COPY, target))
        return;

    // Closed encryption is overwritten: from there on it is a plain partition, so the slicing is wanted
    std::unique_ptr<Partition> pasted(p.fstype == FS_LUKS && !p.busy ? new Partition(p) : p.clone());
    pasted->alignment = ALIGN_STRICT;
    Partition &fs = pasted->get_filesystem_partition();
    fs.fstype = copied.fstype;
    fs.set_filesystem_label(copied.get_filesystem_label());
    fs.uuid = copied.uuid;
    const Sector size = fs.get_sector_length();
    if (!copied.sector_usage_known())
        fs.set_sector_usage(-1, -1);
    else if (copied.get_sector_length() == size)
        fs.set_sector_usage(copied.sectors_used + copied.sectors_unused, copied.sectors_unused);
    else
        fs.set_sector_usage(size, size - copied.sectors_used);
    fs.clear_messages();
    GParted_Core::compose_partition_flags(*pasted, m_devices[target.device].disktype);

    auto operation = std::make_unique<OperationCopy>(m_devices[target.device], p, *pasted, *m_copied);
    const Glib::ustring path = p.get_path();
    add(std::move(operation));
    if (!lvm)
        m_wire.tell("warning", _("You have pasted into an existing partition"), Glib::ustring::compose(_("The data in %1 will be lost if you apply this operation."), path));
    rebuild();
}

void Session::remove(const Target &target)
{
    const Device &device = m_devices[target.device];
    const Partition &p = *target.partition;
    if (p.fstype == FS_LVM2_PV && !p.get_mountpoint().empty() && !confirmLvm(OPERATION_DELETE, target))
        return;
    // Logical partitions after this one get another number, which breaks the ones in use
    if (p.type == TYPE_LOGICAL && p.status != STAT_NEW && p.partition_number < device.highest_busy)
        return m_wire.tell("error", Glib::ustring::compose(_("Unable to delete %1!"), p.get_path()),
                           Glib::ustring::compose(_("Please unmount any logical partitions having a number higher than %1"), p.partition_number));
    if (m_copied && p.get_path() == m_copied->get_path()) {
        const QString answer = m_wire.ask({{"kind", "question"}, {"title", q(Glib::ustring::compose(_("Are you sure you want to delete %1?"), p.get_path()))},
            {"text", QString::fromUtf8(_("After deletion this partition is no longer available for copying."))}, {"confirm", "delete"}});
        if (answer != "yes")
            return;
        m_copied.reset();
    }
    if (p.status == STAT_NEW) {
        // It never got to the disk: forget it and everything that was going to be done with it
        const Glib::ustring path = p.get_path();
        std::erase_if(m_operations, [&](const std::unique_ptr<Operation> &operation) {
            return operation->m_type != OPERATION_DELETE && operation->get_partition_new().get_path() == path;
        });
        renumber();
    } else {
        add(std::make_unique<OperationDelete>(device, p));
    }
    rebuild();
}

void Session::renumber()
{
    m_newCount = 0;
    for (const auto &operation : m_operations)
        if (operation->m_type != OPERATION_DELETE && operation->get_partition_new().status == STAT_NEW)
            m_newCount = std::max(m_newCount, operation->get_partition_new().partition_number);
    ++m_newCount;
}

void Session::format(const QJsonObject &command, const Target &target)
{
    const Device &device = m_devices[target.device];
    const Partition &p = *target.partition;
    const Partition &old = p.get_filesystem_partition();
    const FSType type = fromKey(command[u"fs"].toString());
    if (type != FS_CLEARED && (type == FS_LUKS || !GParted_Core::supported_filesystem(type) || !m_core.get_fs(type).create))
        return;
    if (old.fstype == FS_LVM2_PV && !old.get_mountpoint().empty() && !confirmLvm(OPERATION_FORMAT, target))
        return;

    std::unique_ptr<Partition> formatted;
    if (p.fstype == FS_LUKS && !p.busy) { // closed encryption is erased
        formatted = std::make_unique<Partition>();
        formatted->status = p.status;
    } else {
        formatted.reset(p.clone());
    }
    Partition &fs = formatted->get_filesystem_partition();
    fs.Reset();
    fs.status = old.status;
    fs.Set(old.device_path, old.get_path(), old.partition_number, old.type, type, old.sector_start, old.sector_end, old.sector_size, old.inside_extended, false);
    formatted->name = p.name;
    formatted->set_flags(p.get_flags()); // so that the EFI system partition stays one
    GParted_Core::compose_partition_flags(*formatted, device.disktype);

    FS_Limits limits = GParted_Core::get_filesystem_limits(type, fs);
    const bool encrypted = isOpenLuks(p);
    if (encrypted) {
        const Byte_Value overhead = p.get_byte_length() - old.get_byte_length();
        limits.min_size += overhead;
        if (limits.max_size > 0)
            limits.max_size += overhead;
    }
    const bool small = p.get_byte_length() < limits.min_size;
    if (small || (limits.max_size && p.get_byte_length() > limits.max_size)) {
        const Glib::ustring fsName = Utils::get_filesystem_string(encrypted, type);
        return m_wire.tell("error", Glib::ustring::compose(_("Cannot format this file system to %1"), fsName),
            Glib::ustring::compose(small ? _("A %1 file system requires a partition of at least %2.") : _("A partition with a %1 file system has a maximum size of %2."),
                                   fsName, Utils::format_size(small ? limits.min_size : limits.max_size, 1)));
    }
    add(std::make_unique<OperationFormat>(device, p, *formatted));
    rebuild();
}

void Session::check(const Target &target)
{
    if (!passphraseForResize(*target.partition))
        return;
    add(std::make_unique<OperationCheck>(m_devices[target.device], *target.partition));
    rebuild();
}

void Session::label(const QJsonObject &command, const Target &target)
{
    const Partition &p = *target.partition;
    const Partition &fs = p.get_filesystem_partition();
    const Glib::ustring text = Utils::trim(u(command[u"value"].toString()).substr(0, Utils::get_filesystem_label_maxlength(fs.fstype)));
    if (text == fs.get_filesystem_label())
        return;
    std::unique_ptr<Partition> changed(p.clone());
    changed->get_filesystem_partition().set_filesystem_label(text);
    add(std::make_unique<OperationLabelFileSystem>(m_devices[target.device], p, *changed));
    rebuild();
}

void Session::name(const QJsonObject &command, const Target &target)
{
    const Device &device = m_devices[target.device];
    const Partition &p = *target.partition;
    const Glib::ustring text = Utils::trim(u(command[u"value"].toString()).substr(0, device.get_max_partition_name_length()));
    if (text == p.name)
        return;
    std::unique_ptr<Partition> changed(p.clone());
    changed->name = text;
    add(std::make_unique<OperationNamePartition>(device, p, *changed));
    rebuild();
}

void Session::uuid(const Target &target)
{
    const Partition &p = *target.partition;
    const FSType type = p.get_filesystem_partition().fstype;
    const FileSystem *object = GParted_Core::get_filesystem_object(type);
    if (!object->get_custom_text(CTEXT_CHANGE_UUID_WARNING).empty()) {
        Glib::ustring text;
        for (int i = 1; !object->get_custom_text(CTEXT_CHANGE_UUID_WARNING, i).empty(); ++i)
            text += (i > 1 ? "\n\n" : "") + object->get_custom_text(CTEXT_CHANGE_UUID_WARNING, i);
        m_wire.tell("warning", object->get_custom_text(CTEXT_CHANGE_UUID_WARNING, 0), text);
    }
    std::unique_ptr<Partition> changed(p.clone());
    changed->get_filesystem_partition().uuid = type == FS_NTFS ? UUID_RANDOM_NTFS_HALF : UUID_RANDOM;
    add(std::make_unique<OperationChangeUUID>(m_devices[target.device], p, *changed));
    rebuild();
}

// The flags are the only change that goes to the disk at once. libparted finds the partition by its
// position, so with operations waiting it could be another one.
void Session::flags(const QJsonObject &command, const Target &target)
{
    const Partition &p = *target.partition;
    int waiting = 0;
    for (const auto &operation : m_operations)
        waiting += operation->m_device == m_devices[target.device];
    if (waiting > 0) {
        m_wire.tell("info", counted("%1 operation is currently pending", "%1 operations are currently pending", waiting));
        return m_wire.send("reply", {{"seq", command[u"seq"]}});
    }
    std::map<Glib::ustring, bool> available;
    m_wire.busy("", [&] {
        const Glib::ustring flag = u(command[u"flag"].toString());
        if (!flag.empty())
            m_core.toggle_flag(p, flag, command[u"state"].toBool());
        available = m_core.get_available_flags(p);
    });
    QJsonArray flags;
    for (const auto &[flag, state] : available)
        flags.append(QJsonObject{{"name", q(flag)}, {"on", state}});
    const auto esp = available.find("esp");
    m_wire.send("reply", {{"seq", command[u"seq"]}, {"flags", flags}, {"warning", q(GParted_Core::check_logical_esp_warning(p.type, esp != available.end() && esp->second))}});
}

bool Session::tableAllowed(size_t index)
{
    const Device &device = m_devices[index];
    int active = 0;
    for (size_t i = 0; i < device.partitions.size(); ++i) {
        const Partition &p = device.partitions[i];
        active += p.busy && p.type != TYPE_UNALLOCATED;
        if (p.busy && p.type == TYPE_EXTENDED)
            for (size_t j = 0; j < p.logicals.size(); ++j)
                active += p.logicals[j].busy && p.logicals[j].type != TYPE_UNALLOCATED;
    }
    if (active > 0) {
        m_wire.tell("info", Glib::ustring::compose(ngettext("%1 partition is currently active on device %2", "%1 partitions are currently active on device %2", active), active, device.get_path()),
                    Glib::ustring(_("A new partition table cannot be created when there are active partitions.")) + "  "
                        + _("Active partitions are those that are in use, such as a mounted file system, or enabled swap space."));
        return false;
    }
    if (!m_operations.empty()) {
        m_wire.tell("info", counted("%1 operation is currently pending", "%1 operations are currently pending", int(m_operations.size())),
                    _("A new partition table cannot be created when there are pending operations."));
        return false;
    }
    return true;
}

// Without a type it answers with the ones there are; with one it creates the table, at once.
void Session::tables(const QJsonObject &command, size_t index)
{
    const Device &device = m_devices[index];
    const std::vector<Glib::ustring> types = GParted_Core::get_disklabeltypes();
    const Glib::ustring wanted = u(command[u"type"].toString());
    if (!tableAllowed(index))
        return m_wire.send("reply", {{"seq", command[u"seq"]}});
    if (wanted.empty()) // MBR can't address more than 2^32 sectors
        return m_wire.send("reply", {{"seq", command[u"seq"]}, {"types", list(types)}, {"preferred", device.length < 4LL * GIBIBYTE ? "msdos" : "gpt"}});
    if (std::find(types.begin(), types.end(), wanted) == types.end())
        return;
    bool success = false;
    m_wire.busy(Glib::ustring::compose(_("Create partition table on %1"), device.get_path()), [&] { success = m_core.set_disklabel(device, wanted); });
    if (!success)
        m_wire.tell("error", _("Error while creating partition table"));
    refresh();
}

bool Session::nothingPending(const Target &target, const Glib::ustring &reason)
{
    const Glib::ustring &path = target.partition->get_path();
    const int count = std::count_if(m_operations.begin(), m_operations.end(), [&](const std::unique_ptr<Operation> &operation) {
        return operation->get_partition_original().get_path() == path;
    });
    if (count == 0)
        return true;
    m_wire.tell("info", Glib::ustring::compose(ngettext("%1 operation is currently pending for partition %2", "%1 operations are currently pending for partition %2", count), count, path), reason);
    return false;
}

bool Session::openEncrypted(const Partition &partition, const char *entered, Glib::ustring &message)
{
    const char *password = entered ? entered : PasswordRAMStore::lookup(partition.uuid);
    if (!password || !*password)
        return false;
    const Glib::ustring command = "cryptsetup luksOpen " + Glib::shell_quote(partition.get_path()) + " "
        + Glib::shell_quote(Utils::generate_encryption_mapping_name(partition.get_path()));
    Glib::ustring output, error;
    bool success = false;
    m_wire.busy(Glib::ustring::compose(_("Opening encryption on %1"), partition.get_path()), [&] { success = !Utils::execute_command(command, password, output, error); });
    if (success && entered)
        PasswordRAMStore::store(partition.uuid, entered);
    else if (!success)
        PasswordRAMStore::erase(partition.uuid);
    message = success ? "" : _("Failed to open LUKS encryption");
    return success;
}

void Session::toggleCrypt(const Target &target)
{
    const Partition &p = *target.partition;
    if (!nothingPending(target, p.busy ? _("The close encryption action cannot be performed when there are operations pending for the partition.")
                                       : _("The open encryption action cannot be performed when there are operations pending for the partition.")))
        return;
    if (p.busy) {
        const Glib::ustring command = "cryptsetup luksClose " + Glib::shell_quote(p.get_mountpoint());
        Glib::ustring output, error;
        bool success = false;
        m_wire.busy(Glib::ustring::compose(_("Closing encryption on %1"), p.get_path()), [&] { success = !Utils::execute_command(command, output, error); });
        if (!success)
            m_wire.tell("error", _("Could not close encryption"), {}, "# " + command + "\n" + error);
        return refresh();
    }
    Glib::ustring message;
    for (bool success = openEncrypted(p, nullptr, message); !success;) {
        const QString answer = m_wire.ask({{"kind", "password"}, {"title", q(Glib::ustring::compose(_("LUKS Passphrase %1"), p.get_path()))},
            {"text", q(Glib::ustring::compose(_("Enter LUKS passphrase to open %1"), p.get_path()))}, {"error", q(message)}});
        if (answer.isEmpty())
            return;
        success = openEncrypted(p, answer.toStdString().c_str(), message);
    }
    refresh();
}

bool Session::unmount(const Partition &partition, Glib::ustring &summary, Glib::ustring &log)
{
    const std::vector<Glib::ustring> all = Mount_Info::get_all_mountpoints();
    std::vector<Glib::ustring> skipped;
    for (const Glib::ustring &point : partition.get_mountpoints()) {
        if (std::count(all.begin(), all.end(), point) >= 2) { // another one is mounted over it, or under
            skipped.push_back(point);
            continue;
        }
        // The copies of a bind mount go away together
        Mount_Info::load_cache();
        if (!Mount_Info::is_dev_mounted_at(partition.get_path(), point))
            continue;
        const Glib::ustring command = "umount -v " + Glib::shell_quote(point);
        Glib::ustring output, error;
        if (Utils::execute_command(command, output, error))
            log += "# " + command + "\n" + error;
    }
    if (log.empty() && !skipped.empty())
        summary = Glib::ustring(_("The partition could not be unmounted from the following mount points:")) + "\n\n" + Glib::build_path("\n", skipped) + "\n\n"
            + _("This is because other partitions are also mounted on these mount points.  You are advised to unmount them manually.");
    return log.empty() && skipped.empty();
}

void Session::toggleBusy(const Target &target)
{
    const Partition &fs = target.partition->get_filesystem_partition();
    const Glib::ustring path = fs.get_path(), group = fs.get_mountpoint();
    Glib::ustring reason, doing, failure, command;
    if (fs.fstype == FS_LINUX_SWAP && fs.busy) {
        reason = _("The swapoff action cannot be performed when there are operations pending for the partition.");
        doing = Glib::ustring::compose(_("Deactivating swap on %1"), path);
        failure = _("Could not deactivate swap");
        command = "swapoff -v " + Glib::shell_quote(path);
    } else if (fs.fstype == FS_LINUX_SWAP) {
        reason = _("The swapon action cannot be performed when there are operations pending for the partition.");
        doing = Glib::ustring::compose(_("Activating swap on %1"), path);
        failure = _("Could not activate swap");
        command = "swapon -v " + Glib::shell_quote(path);
    } else if (fs.fstype == FS_LVM2_PV && fs.busy) {
        reason = _("The deactivate Volume Group action cannot be performed when there are operations pending for the partition.");
        doing = Glib::ustring::compose(_("Deactivating Volume Group %1"), group);
        failure = _("Could not deactivate Volume Group");
        command = "lvm vgchange -a n " + Glib::shell_quote(group);
    } else if (fs.fstype == FS_LVM2_PV) {
        reason = _("The activate Volume Group action cannot be performed when there are operations pending for the partition.");
        doing = Glib::ustring::compose(_("Activating Volume Group %1"), group);
        failure = _("Could not activate Volume Group");
        command = "lvm vgchange -a y " + Glib::shell_quote(group);
    } else if (fs.busy) {
        reason = _("The unmount action cannot be performed when there are operations pending for the partition.");
        doing = Glib::ustring::compose(_("Unmounting %1"), path);
        failure = Glib::ustring::compose(_("Could not unmount %1"), path);
    } else {
        return; // mounting is another action
    }
    if (!nothingPending(target, reason))
        return;
    bool success = false;
    Glib::ustring summary, log;
    m_wire.busy(doing, [&] {
        if (command.empty()) {
            success = unmount(fs, summary, log);
            return;
        }
        Glib::ustring output, error;
        success = !Utils::execute_command(command, output, error);
        log = "# " + command + "\n" + error;
    });
    if (!success)
        m_wire.tell("error", failure, summary, log);
    refresh();
}

void Session::mount(const QJsonObject &command, const Target &target)
{
    if (!nothingPending(target, _("The mount action cannot be performed when an operation is pending for the partition.")))
        return;
    const Partition &fs = target.partition->get_filesystem_partition();
    const size_t index = command[u"point"].toInt();
    if (index >= fs.get_mountpoints().size())
        return;
    const Glib::ustring point = fs.get_mountpoints()[index];
    const Glib::ustring what = Glib::shell_quote(fs.get_path()) + " " + Glib::shell_quote(point);
    bool success = false;
    Glib::ustring log;
    m_wire.busy(Glib::ustring::compose(_("mounting %1 on %2"), fs.get_path(), point), [&] {
        // First with the type that mount finds by itself, then with ours
        std::vector<Glib::ustring> attempts{"mount -v " + what};
        const Glib::ustring type = Utils::get_filesystem_kernel_name(fs.fstype);
        if (!type.empty())
            attempts.push_back("mount -v -t " + Glib::shell_quote(type) + " " + what);
        for (const Glib::ustring &attempt : attempts) {
            Glib::ustring output, error;
            success = !Utils::execute_command(attempt, output, error);
            if (success)
                break;
            log += "# " + attempt + "\n" + error + "\n";
        }
    });
    if (!success)
        m_wire.tell("error", Glib::ustring::compose(_("Could not mount %1 on %2"), fs.get_path(), point), {}, log);
    refresh();
}

bool Session::confirmLvm(OperationType type, const Target &target)
{
    const Glib::ustring path = target.partition->get_path();
    const char *title = type == OPERATION_DELETE ? _("You are deleting non-empty LVM2 Physical Volume %1")
        : type == OPERATION_FORMAT ? _("You are formatting over non-empty LVM2 Physical Volume %1") : _("You are pasting over non-empty LVM2 Physical Volume %1");
    const Glib::ustring group = LVM2_PV_Info::get_vg_name(path);
    Glib::ustring log;
    if (!group.empty())
        log = Glib::ustring(_("Volume Group:")) + " " + group + "\n" + _("Members:") + " " + Glib::build_path(", ", LVM2_PV_Info::get_vg_members(group));
    const QString answer = m_wire.ask({{"kind", "warning"}, {"title", q(Glib::ustring::compose(title, path))},
        {"text", q(Glib::ustring(_("Deleting or overwriting the Physical Volume is irrecoverable and will destroy or damage the  Volume Group.")) + "\n\n"
            + _("To avoid destroying or damaging the Volume Group, you are advised to cancel and use external LVM commands to free the Physical Volume before attempting this operation.") + "\n\n"
            + _("Do you want to continue to forcibly delete the Physical Volume?"))}, {"log", q(log)}, {"confirm", "delete"}});
    return answer == u"yes";
}

void Session::add(std::unique_ptr<Operation> operation)
{
    if (operation->m_type == OPERATION_CREATE || operation->m_type == OPERATION_COPY || operation->m_type == OPERATION_RESIZE_MOVE) {
        Glib::ustring error;
        if (!m_core.valid_partition(operation->m_device, operation->get_partition_new(), error))
            return m_wire.tell("error", _("Could not add this operation to the list"), error);
    }
    operation->create_description();
    if (!merge(*operation))
        m_operations.push_back(std::move(operation));
}

static bool samePartition(const Operation &first, const Operation &second)
{
    if (first.m_type == OPERATION_DELETE)
        return false;
    const Glib::ustring &original = second.get_partition_original().get_path();
    if (first.get_partition_new().get_path() == original)
        return true;
    // A copy is about its source too, so that nothing is merged past it
    const auto source = [](const Operation &operation) {
        return operation.m_type == OPERATION_COPY ? static_cast<const OperationCopy &>(operation).get_partition_copied().get_path() : Glib::ustring();
    };
    const Glib::ustring firstSource = source(first), secondSource = source(second);
    return (!firstSource.empty() && (firstSource == original || firstSource == secondSource))
        || (!secondSource.empty() && first.get_partition_new().get_path() == secondSource);
}

bool Session::merge(const Operation &candidate)
{
    for (auto it = m_operations.rbegin(); it != m_operations.rend(); ++it)
        if (samePartition(**it, candidate))
            return (*it)->merge_operations(candidate);
    return false;
}

void Session::undo()
{
    if (m_operations.empty())
        return;
    if (m_operations.back()->m_type == OPERATION_CREATE)
        --m_newCount;
    m_operations.pop_back();
    rebuild();
}

void Session::apply()
{
    if (m_operations.empty())
        return;
    Progress progress(m_wire, m_devices, m_operations);
    progress.apply([this](Operation *operation) { return m_core.apply_operation_to_disk(operation); });
    m_operations.clear();
    m_newCount = 1;
    refresh();
}
