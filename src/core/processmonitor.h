// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "types.h"

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

#include <mutex>

namespace KTune
{

// Live process list read straight from /proc. CPU and disk use are measured
// between two samples, so they show what each process does now (ps shows the
// average since the process started).
class ProcessSampler
{
public:
    ProcessSampler();
    QList<ProcessEntry> sample(ProcessTotals *totals = nullptr);

    struct StatFields {
        QString comm;
        QString state;
        quint64 utime = 0;
        quint64 stime = 0;
        quint64 starttime = 0; // clock ticks after boot
        int threads = 0;
    };
    // "/proc/<pid>/stat"; the name may contain spaces and parentheses.
    static bool parseStatLine(const QByteArray &line, StatFields *out);
    // CPU use between two samples, as a share of the whole machine (0-100).
    static double cpuShare(quint64 ticksDelta, double seconds, long ticksPerSecond, int cpuCount);

private:
    struct Previous {
        quint64 ticks = 0;
        qint64 ioBytes = 0;
    };
    std::mutex m_mutex;
    QHash<int, Previous> m_prev;
    quint64 m_prevCpuTotal = 0;
    quint64 m_prevCpuIdle = 0;
    QElapsedTimer m_clock;
    qint64 m_prevMs = -1;
    long m_ticksPerSecond = 100;
    long m_pageSize = 4096;
    int m_cpuCount = 1;
};

class ProcessMonitor
{
public:
    static QList<ProcessEntry> parsePsOutput(const QString &raw);
    static QList<ProcessEntry> topProcesses(int maxCount = 25, const QString &sortBy = QStringLiteral("rss"));
    static bool terminateProcess(int pid, bool forceKill, QString *errorOut = nullptr);
    static bool isProtectedProcessName(const QString &name);
    // Names (comm) of the processes running now.
    static QSet<QString> runningProcessNames();
};

} // namespace KTune
