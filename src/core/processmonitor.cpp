// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "processmonitor.h"
#include "privilegeexec.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cerrno>
#include <signal.h>
#include <unistd.h>

namespace KTune
{

bool ProcessMonitor::isProtectedProcessName(const QString &name)
{
    static const QSet<QString> kProtected = {
        QStringLiteral("systemd"),
        QStringLiteral("init"),
        QStringLiteral("kwin_wayland"),
        QStringLiteral("kwin_x11"),
        QStringLiteral("plasmashell"),
        QStringLiteral("Xorg"),
        QStringLiteral("dbus-daemon"),
        QStringLiteral("dbus-broker"),
        QStringLiteral("pipewire"),
        QStringLiteral("wireplumber"),
        QStringLiteral("ktune"),
    };
    return kProtected.contains(name);
}

QList<ProcessEntry> ProcessMonitor::parsePsOutput(const QString &raw)
{
    QList<ProcessEntry> list;
    for (const QString &line : raw.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        // The name may contain spaces ("Isolated Web Co").
        static const QRegularExpression re(QStringLiteral("^\\s*(\\d+)\\s+(.+?)\\s+([0-9.,]+)\\s+(\\d+)\\s+(\\S+)\\s*(.*)$"));
        const auto m = re.match(line);
        if (!m.hasMatch()) {
            continue;
        }
        ProcessEntry pe;
        pe.pid = m.captured(1).toInt();
        pe.name = m.captured(2);
        pe.cpuPercent = QString(m.captured(3)).replace(QLatin1Char(','), QLatin1Char('.')).toDouble();
        pe.rssBytes = m.captured(4).toLongLong() * 1024;
        pe.state = m.captured(5);
        pe.commandLine = m.captured(6).trimmed();
        pe.isProtected = isProtectedProcessName(pe.name) || pe.pid <= 1;
        if (pe.rssBytes > 0 || pe.cpuPercent > 0.0) {
            list.append(pe);
        }
    }
    return list;
}

namespace
{

QByteArray readProcFile(const QString &path, qint64 max = 64 * 1024)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) {
        return {};
    }
    return f.read(max);
}

} // namespace

ProcessSampler::ProcessSampler()
{
    m_clock.start();
    const long tps = ::sysconf(_SC_CLK_TCK);
    m_ticksPerSecond = tps > 0 ? tps : 100;
    const long page = ::sysconf(_SC_PAGESIZE);
    m_pageSize = page > 0 ? page : 4096;
    const long cpus = ::sysconf(_SC_NPROCESSORS_ONLN);
    m_cpuCount = cpus > 0 ? int(cpus) : 1;
}

bool ProcessSampler::parseStatLine(const QByteArray &line, StatFields *out)
{
    const int open = line.indexOf('(');
    const int close = line.lastIndexOf(')');
    if (open < 0 || close < open || !out) {
        return false;
    }
    out->comm = QString::fromUtf8(line.mid(open + 1, close - open - 1));
    const QList<QByteArray> f = line.mid(close + 2).trimmed().split(' ');
    // f[0] is field 3 of proc_pid_stat(5): state
    if (f.size() < 20) {
        return false;
    }
    out->state = QString::fromLatin1(f.at(0));
    out->utime = f.at(11).toULongLong();
    out->stime = f.at(12).toULongLong();
    out->threads = f.at(17).toInt();
    out->starttime = f.at(19).toULongLong();
    return true;
}

double ProcessSampler::cpuShare(quint64 ticksDelta, double seconds, long ticksPerSecond, int cpuCount)
{
    if (seconds <= 0.0 || ticksPerSecond <= 0 || cpuCount <= 0) {
        return 0.0;
    }
    return qBound(0.0, double(ticksDelta) / (seconds * double(ticksPerSecond) * cpuCount) * 100.0, 100.0);
}

QList<ProcessEntry> ProcessSampler::sample(ProcessTotals *totals)
{
    const std::lock_guard<std::mutex> lock(m_mutex);
    QList<ProcessEntry> list;

    const qint64 nowMs = m_clock.elapsed();
    const double seconds = m_prevMs >= 0 ? double(nowMs - m_prevMs) / 1000.0 : 0.0;
    const double uptime = QString::fromLatin1(readProcFile(QStringLiteral("/proc/uptime"), 64)).section(QLatin1Char(' '), 0, 0).toDouble();
    const uid_t me = ::getuid();

    QHash<int, Previous> next;
    const QDir proc(QStringLiteral("/proc"));
    for (const QString &pidStr : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool isPid = false;
        const int pid = pidStr.toInt(&isPid);
        if (!isPid) {
            continue;
        }
        const QString base = QStringLiteral("/proc/") + pidStr;
        StatFields st;
        if (!parseStatLine(readProcFile(base + QStringLiteral("/stat"), 4096), &st)) {
            continue; // the process ended meanwhile
        }
        QByteArray cmdline = readProcFile(base + QStringLiteral("/cmdline"), 8192);
        const qint64 rss = QByteArray(readProcFile(base + QStringLiteral("/statm"), 256)).split(' ').value(1).toLongLong() * m_pageSize;
        if (rss <= 0 && cmdline.isEmpty()) {
            continue; // kernel thread
        }
        cmdline.replace('\0', ' ');

        ProcessEntry pe;
        pe.pid = pid;
        pe.name = st.comm;
        pe.commandLine = QString::fromUtf8(cmdline).trimmed();
        pe.rssBytes = rss;
        pe.state = st.state;
        pe.ownedByUser = QFileInfo(base).ownerId() == me;
        pe.isProtected = ProcessMonitor::isProtectedProcessName(pe.name) || pid <= 1;

        qint64 ioTotal = -1;
        const QByteArray io = readProcFile(base + QStringLiteral("/io"), 1024);
        if (!io.isEmpty()) {
            for (const QByteArray &il : io.split('\n')) {
                if (il.startsWith("read_bytes:")) {
                    pe.ioReadBytes = il.mid(11).trimmed().toLongLong();
                } else if (il.startsWith("write_bytes:")) {
                    pe.ioWriteBytes = il.mid(12).trimmed().toLongLong();
                }
            }
            ioTotal = pe.ioReadBytes + pe.ioWriteBytes;
        }

        const quint64 ticks = st.utime + st.stime;
        const auto prev = m_prev.constFind(pid);
        if (prev != m_prev.cend() && seconds > 0.0) {
            pe.cpuPercent = cpuShare(ticks >= prev->ticks ? ticks - prev->ticks : 0, seconds, m_ticksPerSecond, m_cpuCount);
            if (ioTotal >= 0 && prev->ioBytes >= 0 && ioTotal >= prev->ioBytes) {
                pe.ioRateBytes = qint64(double(ioTotal - prev->ioBytes) / seconds);
            }
        } else {
            // First sight of this process: average since it started.
            const double alive = uptime - double(st.starttime) / double(m_ticksPerSecond);
            pe.cpuPercent = alive > 1.0 ? cpuShare(ticks, alive, m_ticksPerSecond, m_cpuCount) : 0.0;
        }
        next.insert(pid, {ticks, ioTotal});
        list.append(pe);
    }

    if (totals) {
        totals->cpuCount = m_cpuCount;
        totals->processCount = list.size();
        // "cpu  user nice system idle iowait irq softirq steal ..."
        const QList<QByteArray> cpu = readProcFile(QStringLiteral("/proc/stat"), 4096).split('\n').value(0).simplified().split(' ');
        quint64 total = 0;
        quint64 idle = 0;
        for (int i = 1; i < cpu.size() && i <= 8; ++i) {
            total += cpu.at(i).toULongLong();
        }
        idle = cpu.value(4).toULongLong() + cpu.value(5).toULongLong();
        if (m_prevCpuTotal > 0 && total > m_prevCpuTotal) {
            const quint64 dt = total - m_prevCpuTotal;
            const quint64 di = idle >= m_prevCpuIdle ? idle - m_prevCpuIdle : 0;
            totals->cpuPercent = qBound(0.0, double(dt - qMin(di, dt)) / double(dt) * 100.0, 100.0);
        } else if (total > 0) {
            totals->cpuPercent = double(total - qMin(idle, total)) / double(total) * 100.0;
        }
        m_prevCpuTotal = total;
        m_prevCpuIdle = idle;

        qint64 memTotalKb = 0;
        qint64 memAvailKb = 0;
        for (const QByteArray &ml : readProcFile(QStringLiteral("/proc/meminfo"), 8192).split('\n')) {
            if (ml.startsWith("MemTotal:")) {
                memTotalKb = ml.mid(9).simplified().split(' ').value(0).toLongLong();
            } else if (ml.startsWith("MemAvailable:")) {
                memAvailKb = ml.mid(13).simplified().split(' ').value(0).toLongLong();
            }
        }
        totals->memTotalBytes = memTotalKb * 1024;
        totals->memUsedBytes = qMax<qint64>(0, memTotalKb - memAvailKb) * 1024;
    }

    m_prev = next;
    m_prevMs = nowMs;
    std::sort(list.begin(), list.end(), [](const ProcessEntry &a, const ProcessEntry &b) {
        return a.rssBytes > b.rssBytes;
    });
    return list;
}

QSet<QString> ProcessMonitor::runningProcessNames()
{
    QSet<QString> names;
    const QDir proc(QStringLiteral("/proc"));
    for (const QString &pidStr : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool isPid = false;
        pidStr.toInt(&isPid);
        if (isPid) {
            const QString comm = QString::fromUtf8(readProcFile(QStringLiteral("/proc/%1/comm").arg(pidStr), 64)).trimmed();
            if (!comm.isEmpty()) {
                names.insert(comm);
            }
        }
    }
    return names;
}

QList<ProcessEntry> ProcessMonitor::topProcesses(int maxCount, const QString &sortBy)
{
    ProcessSampler sampler;
    QList<ProcessEntry> list = sampler.sample();
    if (sortBy == QLatin1String("cpu")) {
        std::sort(list.begin(), list.end(), [](const ProcessEntry &a, const ProcessEntry &b) {
            return a.cpuPercent > b.cpuPercent;
        });
    } else if (sortBy == QLatin1String("io")) {
        std::sort(list.begin(), list.end(), [](const ProcessEntry &a, const ProcessEntry &b) {
            return (a.ioReadBytes + a.ioWriteBytes) > (b.ioReadBytes + b.ioWriteBytes);
        });
    }
    if (list.size() > maxCount) {
        list.resize(maxCount);
    }
    return list;
}

bool ProcessMonitor::terminateProcess(int pid, bool forceKill, QString *errorOut)
{
    if (pid <= 1 || pid == int(::getpid())) {
        if (errorOut) {
            *errorOut = i18nc("proc", "This process cannot be ended (PID %1).", pid);
        }
        return false;
    }
    QFile commF(QStringLiteral("/proc/%1/comm").arg(pid));
    if (commF.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString name = QString::fromUtf8(commF.readAll()).trimmed();
        if (isProtectedProcessName(name)) {
            if (errorOut) {
                *errorOut = i18nc("proc", "%1 is required by the desktop and cannot be ended.", name);
            }
            return false;
        }
    }
    const int sig = forceKill ? SIGKILL : SIGTERM;
    if (::kill(pid_t(pid), sig) != 0) {
        if (errno == EPERM) {
            const PrivilegedResult pr = PrivilegeExec::runCommand(
                QStringLiteral("kill"),
                {forceKill ? QStringLiteral("-KILL") : QStringLiteral("-TERM"), QString::number(pid)},
                i18nc("sudo", "End a process of another user (PID %1)", pid),
                60000);
            if (pr.ok) {
                return true;
            }
            if (errorOut) {
                *errorOut = pr.output.isEmpty()
                    ? i18nc("proc", "Could not end the process (PID %1), even as administrator.", pid)
                    : pr.output;
            }
            return false;
        }
        if (errorOut) {
            *errorOut = i18nc("proc", "Could not end the process (PID %1). It may have already closed.", pid);
        }
        return false;
    }
    return true;
}

} // namespace KTune
