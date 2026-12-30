// SPDX-License-Identifier: GPL-2.0-or-later
// Ported from Dialog_Progress of GParted, (C) Bart Hakvoort, Curtis Gedak, Mike Fleetwood and others.
#include "progress.h"

#include "GParted_Core.h"
#include "ProgressBar.h"
#include <glibmm/main.h>
#include <glibmm/markup.h>
#include <glibmm/miscutils.h>
#include <glibmm/spawn.h>
#include <unistd.h>
#include <sstream>

using namespace GParted;

namespace GParted
{
// The friend that OperationDetail lets at its progress bar.
class Dialog_Progress
{
public:
    static const ProgressBar &bar(const OperationDetail &detail) { return detail.get_progressbar(); }
};
}

// The descriptions are Pango markup: one tag around escaped text.
static QString plain(const Glib::ustring &markup)
{
    QString text = q(markup);
    for (const QString &tag : {QStringLiteral("b"), QStringLiteral("i"), QStringLiteral("tt")}) {
        const QString open = u'<' + tag + u'>', close = QStringLiteral("</") + tag + u'>';
        if (text.startsWith(open) && text.endsWith(close))
            text = text.sliced(open.size(), text.size() - open.size() - close.size());
    }
    QString out;
    out.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        const qsizetype end = text[i] == u'&' ? text.indexOf(u';', i) : -1;
        if (end < 0) {
            out += text[i];
            continue;
        }
        const QStringView name = QStringView(text).sliced(i + 1, end - i - 1);
        if (name == u"lt")
            out += u'<';
        else if (name == u"gt")
            out += u'>';
        else if (name == u"amp")
            out += u'&';
        else if (name == u"quot")
            out += u'"';
        else if (name == u"apos" || name == u"#39")
            out += u'\'';
        else if (name.startsWith(u"#x"))
            out += QChar(char16_t(name.sliced(2).toUInt(nullptr, 16)));
        i = end;
    }
    return out;
}

Progress::Progress(Wire &wire, const std::vector<Device> &devices, OperationVector &operations)
    : m_wire(wire)
    , m_devices(devices)
    , m_operations(operations)
{
}

void Progress::update(const OperationDetail &detail)
{
    const Glib::ustring &path = detail.get_treepath();
    if (!m_changed.contains(path))
        m_order.push_back(path);
    const OperationDetailStatus status = detail.get_status();
    const QString text = plain(detail.get_description());
    m_changed[path] = {{"path", q(path)},
                       {"text", text},
                       {"output", detail.get_description().compare(0, 4, "<tt>") == 0},
                       {"status", int(status)},
                       {"elapsed", q(detail.get_elapsed_time())}};
    if (status == STATUS_WARNING && m_statuses[path] != STATUS_WARNING)
        m_warnings++;
    m_statuses[path] = status;
    if (status == STATUS_EXECUTE)
        m_step = text;
    const ProgressBar &bar = Dialog_Progress::bar(detail);
    m_fraction = bar.running() ? bar.get_fraction() : -1;
    m_progressText = bar.running() ? q(bar.get_text()) : QString();
}

void Progress::flush()
{
    if (m_order.empty())
        return;
    QJsonArray items;
    for (const Glib::ustring &path : m_order)
        items.append(m_changed[path]);
    m_order.clear();
    m_changed.clear();
    m_wire.send("progress", {{"operation", int(m_current)}, {"step", m_step}, {"fraction", m_fraction}, {"text", m_progressText}, {"items", items}});
}

// Keeps the computer from going to sleep or being turned off, where systemd is, until it goes out of scope
class Inhibitor
{
public:
    Inhibitor()
    {
        try {
            Glib::spawn_async_with_pipes("", std::vector<std::string>{"systemd-inhibit", "--what=shutdown:sleep", "--who=Waldrich Disks",
                                             std::string("--why=") + _("Applying pending operations"), "cat"},
                                         Glib::SPAWN_SEARCH_PATH | Glib::SPAWN_STDOUT_TO_DEV_NULL | Glib::SPAWN_STDERR_TO_DEV_NULL,
                                         sigc::slot<void>(), nullptr, &m_hold);
        } catch (const Glib::SpawnError &) {
        }
    }
    ~Inhibitor()
    {
        if (m_hold >= 0)
            close(m_hold);
    }

private:
    int m_hold = -1;
};

void Progress::apply(const std::function<bool(Operation *)> &work)
{
    QJsonArray titles;
    for (size_t i = 0; i < m_operations.size(); ++i) {
        OperationDetail &detail = m_operations[i]->m_operation_detail;
        detail.set_description(m_operations[i]->m_description, FONT_BOLD);
        detail.set_treepath(Utils::num_to_str(i));
        titles.append(q(m_operations[i]->m_description));
    }
    m_wire.send("applying", {{"operations", titles}});

    // Asked once, it stops where that is safe. Asked again, with force, it stops anyway.
    m_wire.cancelled = [this](bool force) {
        if (m_current >= m_operations.size())
            return;
        const bool again = m_cancelled && force;
        m_cancelled = true;
        m_operations[m_current]->m_operation_detail.signal_cancel.emit(again);
    };
    auto timer = Glib::signal_timeout().connect([this] {
        flush();
        return true;
    }, 80);

    const Inhibitor inhibitor;
    bool success = true;
    for (m_current = 0; m_current < m_operations.size() && success && !m_cancelled; ++m_current) {
        Operation *operation = m_operations[m_current].get();
        operation->m_operation_detail.signal_update.connect(sigc::mem_fun(*this, &Progress::update));
        operation->m_operation_detail.set_status(STATUS_EXECUTE);
        flush();
        success = work(operation);
        operation->m_operation_detail.set_success_and_capture_errors(success);
        flush();
    }
    timer.disconnect();
    m_wire.cancelled = {};
    m_wire.send("applied", {{"success", success && m_current == m_operations.size()},
                            {"cancelled", m_cancelled},
                            {"done", int(m_current) - (success ? 0 : 1)},
                            {"warnings", m_warnings},
                            {"report", report()}});
}

static Glib::ustring escaped(const Glib::ustring &text)
{
    return Glib::Markup::escape_text(text);
}

static void writePartition(const Partition& partition, std::ostream& out)
{
    out << "<tr>"
        << "<td>" << (partition.inside_extended ? "&nbsp;&nbsp;&nbsp; " : "") << escaped(partition.get_path()) << "</td>"
        << "<td>" << Partition::get_partition_type_string(partition.type) << "</td>"
        << "<td class='number_col'>" << partition.sector_start << "</td>"
        << "<td class='number_col'>" << partition.sector_end << "</td>"
        << "<td>" << Glib::build_path(", ", partition.get_flags()) << "</td>"
        << "<td>" << escaped(partition.name) << "</td>"
        << "<td>" << partition.get_filesystem_string() << "</td>"
        << "<td>" << escaped(partition.get_filesystem_label()) << "</td>"
        << "<td>" << escaped(Glib::build_path(", ", partition.get_mountpoints())) << "</td>"
        << "</tr>" << std::endl;
}

static void writeDevice(const Device& device, std::ostream& out)
{
    out << "<table>" << std::endl;

    // Device overview information
    out << "<tr><th>" << _("Device:") << "</th><td>" << escaped(device.get_path()) << "</td></tr>" << std::endl;
    out << "<tr><th>" << _("Model:") << "</th><td>" << escaped(device.model) << "</td></tr>" << std::endl;
    out << "<tr><th>" << _("Serial:") << "</th><td>" << escaped(device.serial_number) << "</td></tr>" << std::endl;
    out << "<tr><th>" << _("Sector size:") << "</th><td>" << device.sector_size << "</td></tr>" << std::endl;
    out << "<tr><th>" << _("Total sectors:") << "</th><td>" << device.length << "</td></tr>" << std::endl;

    out << "<tr><td colspan='2'>&nbsp;</td></tr>" << std::endl;

    out << "<tr><th>" << _("Heads:") << "</th><td>" << device.heads << "</td></tr>" << std::endl;
    out << "<tr><th>" << _("Sectors/track:") << "</th><td>" << device.sectors << "</td></tr>" << std::endl;
    out << "<tr><th>" << _("Cylinders:") << "</th><td>" << device.cylinders << "</td></tr>" << std::endl;

    out << "<tr><td colspan='2'>&nbsp;</td></tr>" << std::endl;

    // Partition table type
    out << "<tr><th>" << _("Partition table:") << "</th><td>" << device.disktype << "</td></tr>" << std::endl;

    out << "<tr><td colspan='2'>&nbsp;</td></tr>" << std::endl;
    out << "</table>" << std::endl;

    out << "<table>" << std::endl;

    // Partition headings
    out << "<tr>"
        << "<th>" << _("Partition") << "</th>"
        << "<th>" << _("Type") << "</th>"
        << "<th class='number_col'>" << _("Start") << "</th>"
        << "<th class='number_col'>" << _("End") << "</th>"
        << "<th>" << _("Flags") << "</th>"
        << "<th>" << _("Partition Name") << "</th>"
        << "<th>" << _("File System") << "</th>"
        << "<th>" << _("Label") << "</th>"
        << "<th>" << _("Mount Point") << "</th>"
        << "</tr>" << std::endl;

    // Partition details
    for (unsigned int i = 0; i < device.partitions.size(); i++)
    {
        if (device.partitions[i].type != TYPE_UNALLOCATED)
            writePartition(device.partitions[i], out);

        if (device.partitions[i].type == TYPE_EXTENDED)
        {
            for (unsigned int j = 0; j < device.partitions[i].logicals.size(); j++)
            {
                if (device.partitions[i].logicals[j].type != TYPE_UNALLOCATED)
                    writePartition(device.partitions[i].logicals[j], out);
            }
        }
    }

    out << "</table>" << std::endl;
}

static void writeOperation(const OperationDetail& operationdetail, std::ostream& out)
{
    // Replace '\n' with '<br />'
    Glib::ustring temp = operationdetail .get_description() ;
    for ( unsigned int index = temp .find( "\n" ) ; index < temp .length() ; index = temp .find( "\n" ) )
        temp .replace( index, 1, "<br />" ) ;
    
    //and export everything to some kind of html...
    out << "<table>" << std::endl
    << "<tr>" << std::endl
    << "<td colspan='2'>" << std::endl
    << temp ;
    if ( ! operationdetail .get_elapsed_time() .empty() )
        out << "&nbsp;&nbsp;" << operationdetail .get_elapsed_time() ;
    
    //show status...
    if ( operationdetail .get_status() != STATUS_NONE )
    {
        out << "&nbsp;&nbsp;&nbsp;&nbsp;" ;
        switch ( operationdetail .get_status() )
        {
            case STATUS_EXECUTE:
                out << "( " <<
                        /* TO TRANSLATORS:  EXECUTING
                         * means that the status for this operation is
                         * executing or currently in progress.
                         */
                        _("EXECUTING") << " )" ;
                break ;
            case STATUS_SUCCESS:
                out << "( " <<
                        /* TO" TRANSLATORS:  SUCCESS
                         * means that the status for this operation is
                         * completed successfully.
                         */
                        _("SUCCESS") << " )" ;
                break ;
            case STATUS_ERROR:
                out << "( "
                        /* TO TRANSLATORS:  ERROR
                         * means that the status for this operation is
                         * completed with errors.
                         */
                        << _("ERROR") << " )" ;
                break ;
            case STATUS_INFO:
                out << "( " <<
                        /* TO TRANSLATORS:  INFO
                         * means that the status for this operation is
                         * for your information , or messages from the
                         * libparted library.
                         */
                        _("INFO") << " )" ;
                break ;
            case STATUS_WARNING:
                out << "( " <<
                        /* TO TRANSLATORS:  WARNING
                         * means that the status for this operation is
                         * completed with warnings.  Either the operation
                         * is not supported on the file system in the
                         * partition, or the operation failed but it does
                         * not matter that it failed.
                         */
                        _("WARNING") << " )" ;
                break ;

            default:
                break ;
        }
    }
    
    out << std::endl << "</td>" << std::endl << "</tr>" << std::endl ;

    if (operationdetail.get_children().size())
    {
        out << "<tr>" << std::endl
        << "<td>&nbsp;&nbsp;&nbsp;&nbsp;</td>" << std::endl
        << "<td>" << std::endl ;

        for (unsigned int i = 0; i < operationdetail.get_children().size(); i++)
            writeOperation(*(operationdetail.get_children()[i]), out);

        out << "</td>" << std::endl << "</tr>" << std::endl ;
    }
    out << "</table>" << std::endl ;
    
}

QString Progress::report() const
{
    std::ostringstream out;
    //Write out proper HTML start
    out << "<!DOCTYPE html PUBLIC '-//W3C//DTD XHTML 1.0 Transitional//EN' 'http://www.w3.org/TR/xhtml1/DTD/xhtml1-transitional.dtd'>" << std::endl
    << "<html xmlns='http://www.w3.org/1999/xhtml' xml:lang='" << Utils::get_lang() << "'"
    << " lang='" << Utils::get_lang() << "'>" << std::endl
    << "<head>" << std::endl
    << "<meta http-equiv='Content-Type' content='text/html;charset=utf-8' />" << std::endl
    << "<title>" << _("GParted Details") << "</title>" << std::endl
    << "<style type='text/css'>" << std::endl
    << "table {border:0}" << std::endl  // Disable borders for all tables
    << "th {text-align:left}" << std::endl  // Left align all table headers
    << ".number_col {text-align:right}" << std::endl  // Class for right alignment
    << "</style>" << std::endl
    << "</head>" << std::endl
    << "<body>" << std::endl;

    std::vector<Glib::ustring> lines;
    Utils::split(GParted_Core::get_version_and_config_string(), lines, "\n");
    for (unsigned int i = 0; i < lines.size(); i++)
        out << "<p>" << lines[i] << "</p>" << std::endl;

    // Write out starting device layout
    for (unsigned int i = 0; i < m_devices.size(); i++)
    {
        out << "<p>========================================</p>" << std::endl;
        writeDevice(m_devices[i], out);
    }

    //Write out each operation
    for (unsigned int i = 0; i < m_operations.size(); i++)
    {
        out << "<p>========================================</p>" << std::endl;
        writeOperation(m_operations[i]->m_operation_detail, out);
    }

    //Write out proper HTML finish
    out << "</body>" << std::endl << "</html>" ;
    return QString::fromStdString(out.str());
}
