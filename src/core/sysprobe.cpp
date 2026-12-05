// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "sysprobe.h"
#include "diskscanner.h"

#include <KLocalizedString>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSysInfo>
#include <QTextStream>
#include <QThread>

#include <algorithm>

namespace KTune
{

namespace
{

QString readTextFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(f.readAll()).trimmed();
}

QString runQuick(const QString &program, const QStringList &args, int timeoutMs = 2000, bool *okOut = nullptr)
{
    if (QStandardPaths::findExecutable(program).isEmpty()) {
        if (okOut) {
            *okOut = false;
        }
        return {};
    }
    QProcess p;
    // Output is parsed: force untranslated messages.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    p.setProcessEnvironment(env);
    p.start(program, args);
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(150);
        if (okOut) {
            *okOut = false;
        }
        return {};
    }
    if (okOut) {
        *okOut = (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0);
    }
    return QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError()).trimmed();
}

double parseUnitSeconds(const QString &val, const QString &unit)
{
    bool ok = false;
    const double n = QString(val).replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&ok);
    if (!ok) {
        return 0.0;
    }
    if (unit == QLatin1String("ms")) {
        return n / 1000.0;
    }
    if (unit == QLatin1String("min")) {
        return n * 60.0;
    }
    return n;
}

QString formatUptime(qint64 seconds)
{
    const qint64 days = seconds / 86400;
    const qint64 hrs = (seconds % 86400) / 3600;
    const qint64 mins = (seconds % 3600) / 60;
    if (days > 0) {
        return i18ncp("uptime", "%1 day, %2", "%1 days, %2", days, i18nc("uptime", "%1 h %2 min", hrs, mins));
    }
    if (hrs > 0) {
        return i18nc("uptime", "%1 h %2 min", hrs, mins);
    }
    return i18nc("uptime", "%1 min", mins);
}

QString formatKiBHuman(qint64 kib)
{
    if (kib >= 1024 && (kib % 1024 == 0 || kib >= 2048)) {
        const double mib = double(kib) / 1024.0;
        return QStringLiteral("%1 MiB").arg(mib, 0, 'f', qAbs(mib - qRound64(mib)) < 0.05 ? 0 : 1);
    }
    return QStringLiteral("%1 KiB").arg(kib);
}

qint64 parseSysfsCacheKiB(const QString &szStr)
{
    QString s = szStr.trimmed().toUpper();
    if (s.endsWith(QLatin1Char('K'))) {
        return s.chopped(1).toLongLong();
    }
    if (s.endsWith(QLatin1Char('M'))) {
        return s.chopped(1).toLongLong() * 1024;
    }
    return s.toLongLong();
}

QList<SensorReading> readAllSensors(double &cpuPkgTempOut, double &nvmeTempOut)
{
    QList<SensorReading> out;
    cpuPkgTempOut = 0.0;
    nvmeTempOut = 0.0;
    const QDir hwmonDir(QStringLiteral("/sys/class/hwmon"));
    for (const QString &entry : hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString base = hwmonDir.filePath(entry);
        const QString chip = readTextFile(base + QStringLiteral("/name"));
        for (const QString &tf : QDir(base).entryList({QStringLiteral("temp*_input")}, QDir::Files)) {
            const QString prefix = tf.left(tf.indexOf(QLatin1Char('_')));
            const qint64 milli = readTextFile(base + QLatin1Char('/') + tf).toLongLong();
            if (milli <= 0 || milli > 125000) {
                continue;
            }
            const double c = double(milli) / 1000.0;
            const QString customLabel = readTextFile(base + QLatin1Char('/') + prefix + QStringLiteral("_label"));
            const QString label = customLabel.isEmpty() ? chip : QStringLiteral("%1 · %2").arg(chip, customLabel);
            out.append({label, c});
            if ((chip == QLatin1String("coretemp") || chip == QLatin1String("k10temp")) && cpuPkgTempOut <= 0.0) {
                cpuPkgTempOut = c;
            }
            if (chip == QLatin1String("nvme") && nvmeTempOut <= 0.0) {
                nvmeTempOut = c;
            }
        }
    }
    if (cpuPkgTempOut <= 0.0 && !out.isEmpty()) {
        cpuPkgTempOut = out.first().tempC;
    }
    return out;
}

void readCpuDetails(SystemSnapshot &s)
{
    QString fam, modelId, stepping;
    QFile f(QStringLiteral("/proc/cpuinfo"));
    if (f.open(QIODevice::ReadOnly)) {
        const QString content = QString::fromUtf8(f.readAll());
        double mhzSum = 0.0;
        int mhzCount = 0;
        for (const QString &line : content.split(QLatin1Char('\n'))) {
            const int colon = line.indexOf(QLatin1Char(':'));
            if (colon <= 0) {
                continue;
            }
            const QString k = line.left(colon).trimmed();
            const QString v = line.mid(colon + 1).trimmed();

            if (s.cpuVendor.isEmpty() && k == QLatin1String("vendor_id")) {
                s.cpuVendor = v;
            } else if (s.cpuModel.isEmpty() && k == QLatin1String("model name")) {
                s.cpuModel = v;
            } else if (fam.isEmpty() && k == QLatin1String("cpu family")) {
                fam = v;
            } else if (modelId.isEmpty() && k == QLatin1String("model")) {
                modelId = v;
            } else if (stepping.isEmpty() && k == QLatin1String("stepping")) {
                stepping = v;
            } else if (s.cpuMicrocode.isEmpty() && k == QLatin1String("microcode")) {
                s.cpuMicrocode = v;
            } else if (s.cpuCores == 0 && k == QLatin1String("cpu cores")) {
                s.cpuCores = v.toInt();
            } else if (s.cpuBogoMips.isEmpty() && k == QLatin1String("bogomips")) {
                s.cpuBogoMips = v;
            } else if (s.cpuAddressSizes.isEmpty() && k == QLatin1String("address sizes")) {
                s.cpuAddressSizes = v;
            } else if (s.cpuFlags.isEmpty() && k == QLatin1String("flags")) {
                const QStringList allFlags = v.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                static const QStringList interesting = {
                    QStringLiteral("avx2"), QStringLiteral("avx512f"), QStringLiteral("avx512_vnni"), QStringLiteral("aes"),
                    QStringLiteral("vaes"), QStringLiteral("sha_ni"), QStringLiteral("fma"), QStringLiteral("rdrand"),
                    QStringLiteral("rdseed"), QStringLiteral("vmx"), QStringLiteral("svm")
                };
                for (const QString &fl : interesting) {
                    if (allFlags.contains(fl)) {
                        s.cpuFlags << fl.toUpper();
                    }
                }
                if (allFlags.contains(QLatin1String("vmx"))) {
                    s.virtualization = QStringLiteral("Intel VT-x");
                } else if (allFlags.contains(QLatin1String("svm"))) {
                    s.virtualization = QStringLiteral("AMD-V");
                }
            } else if (k == QLatin1String("cpu MHz")) {
                mhzSum += v.toDouble();
                ++mhzCount;
            }
        }
        if (mhzCount > 0) {
            s.cpuCurMhz = mhzSum / mhzCount;
        }
    }
    if (!fam.isEmpty() || !modelId.isEmpty()) {
        s.cpuFamilyModelStepping = QStringLiteral("Family %1 · Model %2 · Stepping %3").arg(fam, modelId, stepping);
    }

    const QDir cpuRoot(QStringLiteral("/sys/devices/system/cpu"));
    const QStringList cpuEntries = cpuRoot.entryList({QStringLiteral("cpu[0-9]*")}, QDir::Dirs);
    s.cpuThreads = cpuEntries.size();
    if (s.cpuCores == 0) {
        s.cpuCores = s.cpuThreads;
    }

    // Live per-core clocks directly from scaling_cur_freq (more accurate than /proc/cpuinfo snapshot)
    QList<int> coreMhz;
    double sysfsSum = 0.0;
    for (int i = 0; i < s.cpuThreads; ++i) {
        const qint64 khz = readTextFile(QStringLiteral("/sys/devices/system/cpu/cpu%1/cpufreq/scaling_cur_freq").arg(i)).toLongLong();
        if (khz > 0) {
            const int mhz = int(khz / 1000);
            coreMhz.append(mhz);
            sysfsSum += mhz;
        }
    }
    if (!coreMhz.isEmpty()) {
        s.cpuCurMhz = sysfsSum / double(coreMhz.size());
        QStringList strs;
        for (int i = 0; i < qMin(8, coreMhz.size()); ++i) {
            strs << QString::number(coreMhz.at(i));
        }
        s.cpuPerCoreMhzText = strs.join(QStringLiteral(" / ")) + QStringLiteral(" MHz");
    }

    const qint64 minKhz = readTextFile(QStringLiteral("/sys/devices/system/cpu/cpufreq/policy0/cpuinfo_min_freq")).toLongLong();
    const qint64 maxKhz = readTextFile(QStringLiteral("/sys/devices/system/cpu/cpufreq/policy0/cpuinfo_max_freq")).toLongLong();
    if (minKhz > 0) {
        s.cpuMinMhz = double(minKhz) / 1000.0;
    }
    if (maxKhz > 0) {
        s.cpuMaxMhz = double(maxKhz) / 1000.0;
    }

    s.cpuDriver = readTextFile(QStringLiteral("/sys/devices/system/cpu/cpufreq/policy0/scaling_driver"));
    s.cpuGovernor = readTextFile(QStringLiteral("/sys/devices/system/cpu/cpufreq/policy0/scaling_governor"));
    s.cpuAvailGovernors = readTextFile(QStringLiteral("/sys/devices/system/cpu/cpufreq/policy0/scaling_available_governors"))
                              .replace(QLatin1Char(' '), QStringLiteral(", "));
    s.cpuEpp = readTextFile(QStringLiteral("/sys/devices/system/cpu/cpufreq/policy0/energy_performance_preference"));
    s.cpuAvailEpp = readTextFile(QStringLiteral("/sys/devices/system/cpu/cpufreq/policy0/energy_performance_available_preferences"))
                        .replace(QLatin1Char(' '), QStringLiteral(", "));
    s.cpuSmtActive = readTextFile(QStringLiteral("/sys/devices/system/cpu/smt/active")) == QLatin1String("1");

    const QString noTurbo = readTextFile(QStringLiteral("/sys/devices/system/cpu/intel_pstate/no_turbo"));
    if (!noTurbo.isEmpty()) {
        s.cpuTurboEnabled = (noTurbo == QLatin1String("0"));
    } else {
        const QString boost = readTextFile(QStringLiteral("/sys/devices/system/cpu/cpufreq/boost"));
        if (!boost.isEmpty()) {
            s.cpuTurboEnabled = (boost == QLatin1String("1"));
        }
    }

    // Aggregate cache totals across unique shared_cpu_list instances (just like lscpu)
    struct CacheAccum {
        qint64 perInstanceKiB = 0;
        QString rawSize;
        QSet<QString> uniqueMaps;
    };
    CacheAccum l1d, l1i, l2, l3;
    for (int c = 0; c < qMax(1, s.cpuThreads); ++c) {
        const QDir cacheDir(QStringLiteral("/sys/devices/system/cpu/cpu%1/cache").arg(c));
        for (const QString &idx : cacheDir.entryList({QStringLiteral("index*")}, QDir::Dirs)) {
            const QString base = cacheDir.filePath(idx);
            const QString lvl = readTextFile(base + QStringLiteral("/level"));
            const QString tp = readTextFile(base + QStringLiteral("/type"));
            const QString sz = readTextFile(base + QStringLiteral("/size"));
            const QString map = readTextFile(base + QStringLiteral("/shared_cpu_list"));
            if (sz.isEmpty() || map.isEmpty()) {
                continue;
            }
            const qint64 kib = parseSysfsCacheKiB(sz);
            CacheAccum *acc = nullptr;
            if (lvl == QLatin1String("1") && tp == QLatin1String("Data")) {
                acc = &l1d;
            } else if (lvl == QLatin1String("1") && tp == QLatin1String("Instruction")) {
                acc = &l1i;
            } else if (lvl == QLatin1String("2")) {
                acc = &l2;
            } else if (lvl == QLatin1String("3")) {
                acc = &l3;
            }
            if (acc) {
                acc->perInstanceKiB = kib;
                acc->rawSize = sz;
                acc->uniqueMaps.insert(map);
            }
        }
    }
    auto fmtCache = [](const CacheAccum &a) -> QString {
        if (a.uniqueMaps.isEmpty()) {
            return {};
        }
        const int inst = a.uniqueMaps.size();
        const QString tot = formatKiBHuman(a.perInstanceKiB * inst);
        return inst > 1 ? QStringLiteral("%1 (%2×%3)").arg(tot).arg(inst).arg(a.rawSize) : tot;
    };
    if (!l1d.uniqueMaps.isEmpty() || !l1i.uniqueMaps.isEmpty()) {
        s.cpuL1Cache = QStringLiteral("%1 D / %2 I").arg(fmtCache(l1d), fmtCache(l1i));
    }
    s.cpuL2Cache = fmtCache(l2);
    s.cpuL3Cache = fmtCache(l3);

    // Hardware vulnerability mitigations summary
    const QDir vDir(QStringLiteral("/sys/devices/system/cpu/vulnerabilities"));
    if (vDir.exists()) {
        int mitigated = 0;
        int unaffected = 0;
        int vulnerable = 0;
        for (const QString &vf : vDir.entryList(QDir::Files)) {
            const QString txt = readTextFile(vDir.filePath(vf));
            if (txt.startsWith(QLatin1String("Not affected"))) {
                ++unaffected;
            } else if (txt.contains(QLatin1String("Vulnerable"), Qt::CaseInsensitive) && !txt.contains(QLatin1String("Mitigation"))) {
                ++vulnerable;
            } else if (!txt.isEmpty()) {
                ++mitigated;
            }
        }
        s.cpuVulnerabilities = i18nc("cpu vuln", "%1 mitigated · %2 not affected · %3 exposed", mitigated, unaffected, vulnerable);
    }
}

void readMemoryBreakdown(MemoryBreakdown &m)
{
    QFile f(QStringLiteral("/proc/meminfo"));
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    qint64 buffers = 0, cached = 0, sreclaim = 0, shmem = 0, swapFree = 0;
    const QString content = QString::fromUtf8(f.readAll());
    for (const QString &line : content.split(QLatin1Char('\n'))) {
        const QStringList parts = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (parts.size() < 2) {
            continue;
        }
        const qint64 kb = parts.at(1).toLongLong() * 1024;
        if (parts.at(0) == QLatin1String("MemTotal:")) {
            m.totalBytes = kb;
        } else if (parts.at(0) == QLatin1String("MemFree:")) {
            m.freeBytes = kb;
        } else if (parts.at(0) == QLatin1String("MemAvailable:")) {
            m.availableBytes = kb;
        } else if (parts.at(0) == QLatin1String("Buffers:")) {
            buffers = kb;
        } else if (parts.at(0) == QLatin1String("Cached:")) {
            cached = kb;
        } else if (parts.at(0) == QLatin1String("SReclaimable:")) {
            sreclaim = kb;
        } else if (parts.at(0) == QLatin1String("Shmem:")) {
            shmem = kb;
        } else if (parts.at(0) == QLatin1String("SwapTotal:")) {
            m.swapTotalBytes = kb;
        } else if (parts.at(0) == QLatin1String("SwapFree:")) {
            swapFree = kb;
        }
    }
    m.swapUsedBytes = qMax<qint64>(0, m.swapTotalBytes - swapFree);
    m.cacheReclaimBytes = qMax<qint64>(0, buffers + cached + sreclaim - shmem);
    m.activeAppBytes = qMax<qint64>(0, m.totalBytes - m.availableBytes);
    if (m.activeAppBytes + m.cacheReclaimBytes + m.freeBytes > m.totalBytes) {
        m.cacheReclaimBytes = qMax<qint64>(0, m.totalBytes - m.activeAppBytes - m.freeBytes);
    }
    m.swappiness = readTextFile(QStringLiteral("/proc/sys/vm/swappiness")).toInt();
}

void readPowerTelemetry(PowerTelemetry &pt, bool sampleRaplDelta)
{
    const QDir psDir(QStringLiteral("/sys/class/power_supply"));
    for (const QString &entry : psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString base = psDir.filePath(entry);
        const QString type = readTextFile(base + QStringLiteral("/type"));
        if (type == QLatin1String("Mains") || entry.startsWith(QLatin1String("AC")) || entry.startsWith(QLatin1String("ADP"))) {
            const QString online = readTextFile(base + QStringLiteral("/online"));
            if (!online.isEmpty()) {
                pt.acKnown = true;
                pt.acOnline = (online == QLatin1String("1"));
            }
        } else if (type == QLatin1String("Battery") || entry.startsWith(QLatin1String("BAT"))) {
            pt.hasBattery = true;
            pt.batteryStatus = readTextFile(base + QStringLiteral("/status"));
            pt.batteryCapacityPct = readTextFile(base + QStringLiteral("/capacity")).toInt();
            pt.batteryCycles = readTextFile(base + QStringLiteral("/cycle_count")).toInt();
            pt.batteryTech = readTextFile(base + QStringLiteral("/technology"));
            pt.batteryModel = QStringLiteral("%1 %2").arg(readTextFile(base + QStringLiteral("/manufacturer")), readTextFile(base + QStringLiteral("/model_name"))).trimmed();

            const double fullUw = readTextFile(base + QStringLiteral("/energy_full")).toDouble();
            const double designUw = readTextFile(base + QStringLiteral("/energy_full_design")).toDouble();
            const double nowUw = readTextFile(base + QStringLiteral("/energy_now")).toDouble();
            const double voltUv = readTextFile(base + QStringLiteral("/voltage_now")).toDouble();
            const double pwrUw = readTextFile(base + QStringLiteral("/power_now")).toDouble();
            if (fullUw > 0 && designUw > 0) {
                pt.batteryFullWh = fullUw / 1000000.0;
                pt.batteryDesignWh = designUw / 1000000.0;
                pt.batteryHealthPct = qMin(100.0, (fullUw / designUw) * 100.0);
            }
            if (nowUw > 0) {
                pt.batteryEnergyNowWh = nowUw / 1000000.0;
            }
            if (voltUv > 0) {
                pt.batteryVoltageV = voltUv / 1000000.0;
            }
            if (pwrUw > 0) {
                pt.batteryRateW = pwrUw / 1000000.0;
            }
        }
    }

    const qint64 pl1Uw = readTextFile(QStringLiteral("/sys/class/powercap/intel-rapl:0/constraint_0_power_limit_uw")).toLongLong();
    const qint64 pl2Uw = readTextFile(QStringLiteral("/sys/class/powercap/intel-rapl:0/constraint_1_power_limit_uw")).toLongLong();
    if (pl1Uw > 0) {
        pt.raplPl1Watts = int(pl1Uw / 1000000);
    }
    if (pl2Uw > 0) {
        pt.raplPl2Watts = int(pl2Uw / 1000000);
    }

    if (sampleRaplDelta) {
        const QString ePath = QStringLiteral("/sys/class/powercap/intel-rapl:0/energy_uj");
        QFile ef(ePath);
        if (ef.open(QIODevice::ReadOnly)) {
            const qint64 e1 = QString::fromUtf8(ef.readAll()).trimmed().toLongLong();
            ef.close();
            QElapsedTimer et;
            et.start();
            QThread::msleep(65);
            if (ef.open(QIODevice::ReadOnly)) {
                const qint64 e2 = QString::fromUtf8(ef.readAll()).trimmed().toLongLong();
                const double dtSec = double(et.nsecsElapsed()) / 1e9;
                if (e2 >= e1 && dtSec > 0.01) {
                    pt.cpuPackageWatts = double(e2 - e1) / 1e6 / dtSec;
                }
            }
        }
    }
}

QList<VaapiCodecSupport> parseVaapiCodecs(const QString &vainfoOut)
{
    auto hasDec = [&](const QString &prefix) {
        for (const QString &l : vainfoOut.split(QLatin1Char('\n'))) {
            if (l.contains(prefix) && l.contains(QLatin1String("VAEntrypointVLD"))) {
                return true;
            }
        }
        return false;
    };
    auto hasEnc = [&](const QString &prefix) {
        for (const QString &l : vainfoOut.split(QLatin1Char('\n'))) {
            if (l.contains(prefix) && l.contains(QLatin1String("VAEntrypointEnc"))) {
                return true;
            }
        }
        return false;
    };
    return {
        {QStringLiteral("H.264 / AVC"), hasDec(QStringLiteral("VAProfileH264")), hasEnc(QStringLiteral("VAProfileH264"))},
        {QStringLiteral("VP9 (YouTube)"), hasDec(QStringLiteral("VAProfileVP9")), hasEnc(QStringLiteral("VAProfileVP9"))},
        {QStringLiteral("HEVC / H.265"), hasDec(QStringLiteral("VAProfileHEVC")), hasEnc(QStringLiteral("VAProfileHEVC"))},
        {QStringLiteral("VP8"), hasDec(QStringLiteral("VAProfileVP8")), hasEnc(QStringLiteral("VAProfileVP8"))},
        {QStringLiteral("AV1"), hasDec(QStringLiteral("VAProfileAV1")), hasEnc(QStringLiteral("VAProfileAV1"))},
    };
}

// Static immutable hardware cache so subsequent refreshes don't re-spawn lspci/vulkaninfo/glxinfo/boot blame
struct StaticProbeCache {
    bool populated = false;
    QString bootTotalText;
    QString bootUserspaceText;
    double bootTotalSecs = 0.0;
    QList<BootBlameEntry> bootBlameTop;
    QList<PciDeviceInfo> pciDevices;
    QList<UsbDeviceInfo> usbDevices;
    QString gpuName;
    QString gpuDriver;
    QString gpuOpenGl;
    QString gpuVulkan;
    QString gpuVramText;
    bool vaapiReady = false;
    QString vaapiDriver;
    QList<VaapiCodecSupport> vaapiCodecs;
};

QMutex g_cacheMutex;
StaticProbeCache g_hwCache;

} // namespace

void SysProbe::buildHealthChecks(SystemSnapshot &s)
{
    // Checks focus on storage and performance. Each one is only added when it
    // applies to this machine, and the score is the share of points earned by
    // the checks that were added, so missing hardware never lowers it.
    s.checks.clear();
    int earned = 0;
    int possible = 0;
    auto addCheck = [&](const QString &id, const QString &title, const QString &status, const QString &detail,
                        const QString &cat, bool ok, const QString &actionId, int pts) {
        s.checks.append({id, title, status, detail, cat, ok, !ok && !actionId.isEmpty(), actionId});
        possible += pts;
        if (ok) {
            earned += pts;
        }
    };
    const QLocale loc;

    // --- Storage -------------------------------------------------------------
    const DiskMountInfo *worst = nullptr;
    for (const DiskMountInfo &m : s.mounts) {
        if (m.isReadOnly || m.totalBytes < (1LL << 30)) {
            continue; // skip read-only and tiny (EFI/boot) partitions
        }
        if (!worst || m.usedPercent > worst->usedPercent) {
            worst = &m;
        }
    }
    if (worst) {
        const bool ok = worst->usedPercent < 90;
        addCheck(QStringLiteral("disk_space"),
                 i18nc("health check", "Free disk space"),
                 i18nc("status", "%1 is %2% full, with %3 free", worst->mountPoint, worst->usedPercent, loc.formattedDataSize(worst->freeBytes)),
                 i18nc("detail", "With less than 10% free, the system slows down and updates can fail. Clean caches or look for large files."),
                 QStringLiteral("storage"), ok, QStringLiteral("open_storage"), 25);
    }

    bool hasSsd = false;
    for (const PhysicalDiskInfo &d : s.physicalDisks) {
        hasSsd = hasSsd || !d.rotational;
    }
    if (hasSsd && s.fullProbe) {
        addCheck(QStringLiteral("fstrim"),
                 i18nc("health check", "Weekly SSD maintenance (TRIM)"),
                 s.fstrimTimerEnabled ? i18nc("status", "Enabled") : i18nc("status", "Disabled"),
                 i18nc("detail", "Keeps the SSD fast and reduces wear."),
                 QStringLiteral("storage"), s.fstrimTimerEnabled, QStringLiteral("enable_fstrim"), 10);
    }

    if (s.balooRunning) {
        addCheck(QStringLiteral("baloo"),
                 i18nc("health check", "File search and build folders"),
                 s.balooExcludesDevDirs ? i18nc("status", "Build folders are skipped")
                                        : i18nc("status", "Build folders are being indexed (index: %1)", loc.formattedDataSize(s.balooIndexBytes)),
                 i18nc("detail", "Indexing node_modules, build and target uses disk and CPU for files you never search."),
                 QStringLiteral("storage"), s.balooExcludesDevDirs, QStringLiteral("tune_baloo"), 5);
    }

    // --- Performance ---------------------------------------------------------
    if (s.memory.totalBytes > 0) {
        const double availRatio = double(s.memory.availableBytes) / double(s.memory.totalBytes);
        addCheck(QStringLiteral("ram_pressure"),
                 i18nc("health check", "Available memory"),
                 i18nc("status", "%1 of %2 available", loc.formattedDataSize(s.memory.availableBytes), loc.formattedDataSize(s.memory.totalBytes)),
                 i18nc("detail", "With less than 10% available, the system becomes slow. Close the programs that use the most memory."),
                 QStringLiteral("performance"), availRatio >= 0.10, QStringLiteral("open_processes"), 15);
    }

    if (s.cpuTempC > 0.0) {
        addCheck(QStringLiteral("thermal"),
                 i18nc("health check", "CPU temperature"),
                 i18nc("status", "%1 °C", QString::number(s.cpuTempC, 'f', 0)),
                 i18nc("detail", "Above 90 °C the processor slows itself down. Look for programs using too much CPU, dust or a blocked fan."),
                 QStringLiteral("performance"), s.cpuTempC < 90.0, QStringLiteral("open_diagnostics"), 15);
    }

    if (s.fullProbe) {
        addCheck(QStringLiteral("earlyoom"),
                 i18nc("health check", "Protection against freezes (earlyoom)"),
                 s.earlyoomActive ? (s.earlyoomProtectsWayland ? i18nc("status", "On, with the desktop protected") : i18nc("status", "On, but it may close the desktop itself"))
                                  : i18nc("status", "Off"),
                 i18nc("detail", "When memory runs out, closes the program using the most memory before everything freezes."),
                 QStringLiteral("performance"), s.earlyoomActive && s.earlyoomProtectsWayland, QStringLiteral("toggle_earlyoom"), 10);
    }

    if (s.scxAvailable && s.fullProbe) {
        addCheck(QStringLiteral("scx"),
                 i18nc("health check", "CPU scheduler for desktop use (sched_ext)"),
                 !s.scxScheduler.isEmpty() ? i18nc("status", "Using %1 (%2)", s.scxScheduler, s.scxMode) : i18nc("status", "Kernel default"),
                 i18nc("detail", "Keeps the desktop responsive while heavy tasks run."),
                 QStringLiteral("performance"), !s.scxScheduler.isEmpty(), QStringLiteral("open_performance"), 5);
    }

    if (s.vaapiReady && s.fullProbe) {
        addCheck(QStringLiteral("vaapi"),
                 i18nc("health check", "Video playback on the GPU (VA-API)"),
                 s.firefoxVaapiConfigured ? i18nc("status", "On in the browser") : i18nc("status", "Available, but off in the browser"),
                 i18nc("detail", "Playing video on the GPU saves power and keeps the computer cool."),
                 QStringLiteral("performance"), s.firefoxVaapiConfigured, QStringLiteral("enable_vaapi"), 5);
    }

    if (s.hasWifi && s.fullProbe) {
        // Judge the radio's live state: a saved config only takes effect
        // when the connection is (re)activated.
        const bool ok = !s.wifiPowerSaveOn;
        addCheck(QStringLiteral("wifi_ps"),
                 i18nc("health check", "Wi-Fi power saving"),
                 ok ? i18nc("status", "Off, for a stable connection")
                    : (s.wifiPowersaveConfOff ? i18nc("status", "Turned off, but still active until the Wi-Fi reconnects")
                                              : i18nc("status", "On, which can cause lag")),
                 i18nc("detail", "On some Wi-Fi cards, power saving causes lag and packet loss."),
                 QStringLiteral("performance"), ok, QStringLiteral("disable_wifi_ps"), 5);
    }

    // --- Boot ----------------------------------------------------------------
    if (s.bootTotalSecs > 0.0) {
        addCheck(QStringLiteral("boot_time"),
                 i18nc("health check", "Boot time"),
                 i18nc("status", "The last boot took %1", displayDuration(s.bootTotalText)),
                 i18nc("detail", "Turn off apps and services you don't need to start faster."),
                 QStringLiteral("boot"), s.bootTotalSecs <= 30.0, QStringLiteral("open_startup"), 10);
    }

    if (s.fullProbe) {
        addCheck(QStringLiteral("wait_online"),
                 i18nc("health check", "Waiting for the network at boot"),
                 s.waitOnlineEnabled ? i18nc("status", "The boot waits for the network") : i18nc("status", "The boot does not wait"),
                 i18nc("detail", "Waiting can add several seconds to the boot. Without it, the Wi-Fi still connects normally."),
                 QStringLiteral("boot"), !s.waitOnlineEnabled, QStringLiteral("toggle_wait_online"), 5);

        QStringList failedNames;
        for (const FailedUnit &u : s.failedUnits) {
            failedNames << u.description;
        }
        addCheck(QStringLiteral("failed_units"),
                 i18nc("health check", "Failed services"),
                 s.failedUnits.isEmpty() ? i18nc("status", "None") : i18ncp("status", "%1 service failed to start", "%1 services failed to start", s.failedUnits.size()),
                 s.failedUnits.isEmpty() ? i18nc("detail", "All services started normally.") : failedNames.join(QStringLiteral(", ")),
                 QStringLiteral("system"), s.failedUnits.isEmpty(), QStringLiteral("open_diagnostics"), 10);
    }

    s.healthScore = possible > 0 ? qBound(0, qRound(100.0 * earned / possible), 100) : 100;
}

bool SysProbe::parseBootTimeOutput(const QString &text, QString &totalOut, QString &userspaceOut, double &totalSecsOut)
{
    totalOut.clear();
    userspaceOut.clear();
    totalSecsOut = 0.0;
    static const QRegularExpression reTotal(QStringLiteral("=\\s*([0-9.,]+)\\s*(min|s|ms)"));
    static const QRegularExpression reUser(QStringLiteral("([0-9.,]+)\\s*(min|s|ms)\\s*\\(userspace\\)"));
    static const QRegularExpression reMinSec(QStringLiteral("=\\s*(\\d+)min\\s+([0-9.,]+)s"));

    const auto mMin = reMinSec.match(text);
    if (mMin.hasMatch()) {
        const double mins = mMin.captured(1).toDouble();
        const double secs = QString(mMin.captured(2)).replace(QLatin1Char(','), QLatin1Char('.')).toDouble();
        totalSecsOut = mins * 60.0 + secs;
        totalOut = QStringLiteral("%1m %2s").arg(int(mins)).arg(secs, 0, 'f', 1);
    } else {
        const auto mTot = reTotal.match(text);
        if (!mTot.hasMatch()) {
            return false;
        }
        totalSecsOut = parseUnitSeconds(mTot.captured(1), mTot.captured(2));
        totalOut = QStringLiteral("%1s").arg(totalSecsOut, 0, 'f', 1);
    }

    const auto mUser = reUser.match(text);
    if (mUser.hasMatch()) {
        const double uSecs = parseUnitSeconds(mUser.captured(1), mUser.captured(2));
        userspaceOut = QStringLiteral("%1s").arg(uSecs, 0, 'f', 1);
    }
    return true;
}

QList<BootBlameEntry> SysProbe::parseBootBlameOutput(const QString &text, int limit)
{
    QList<BootBlameEntry> out;
    static const QRegularExpression reLine(QStringLiteral("^\\s*(?:(\\d+)min\\s+)?([0-9.,]+)(ms|s)\\s+(\\S+)"));
    for (const QString &line : text.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const auto m = reLine.match(line);
        if (!m.hasMatch()) {
            continue;
        }
        const double mins = m.captured(1).isEmpty() ? 0.0 : m.captured(1).toDouble();
        const double base = parseUnitSeconds(m.captured(2), m.captured(3));
        const int ms = int((mins * 60.0 + base) * 1000.0);
        const QString unit = m.captured(4);
        // Devices only show when hardware appeared; there is nothing to turn off.
        if (unit.endsWith(QLatin1String(".device"))) {
            continue;
        }
        out.append({unit, ms});
        if (out.size() >= limit) {
            break;
        }
    }
    return out;
}

QList<FailedUnit> SysProbe::parseFailedUnits(const QString &text, bool userScope)
{
    QList<FailedUnit> out;
    static const QRegularExpression re(QStringLiteral("^(?:[●×*]\\s+)?(\\S+\\.\\w+)\\s+\\S+\\s+\\S+\\s+\\S+\\s*(.*)$"));
    for (const QString &line : text.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const auto m = re.match(line.trimmed());
        if (m.hasMatch()) {
            const QString desc = m.captured(2).trimmed();
            out.append({m.captured(1), desc.isEmpty() ? m.captured(1) : desc, userScope});
        }
    }
    return out;
}

QList<BootLogError> SysProbe::parseBootErrors(const QString &text)
{
    QList<BootLogError> all;
    static const QRegularExpression re(QStringLiteral("^\\S+\\s+\\d+\\s+(\\d\\d:\\d\\d:\\d\\d)\\s+\\S+\\s+(.+?)(?:\\[\\d+\\])?:\\s(.*)$"));
    for (const QString &line : text.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const auto m = re.match(line);
        if (m.hasMatch()) {
            all.append({m.captured(1), m.captured(2), m.captured(3).trimmed(), 1});
        } else if (line.startsWith(QLatin1Char(' ')) && !all.isEmpty()) {
            all.last().message += QLatin1Char('\n') + line.trimmed(); // continuation of a multi-line message
        }
    }
    QList<BootLogError> out;
    QHash<QString, int> seen;
    for (int i = all.size() - 1; i >= 0; --i) {
        const QString key = all.at(i).source + QLatin1Char('\n') + all.at(i).message;
        if (const auto it = seen.constFind(key); it != seen.constEnd()) {
            ++out[*it].count;
        } else {
            seen.insert(key, out.size());
            out.append(all.at(i));
        }
    }
    return out;
}

QString SysProbe::displayDuration(const QString &raw)
{
    QString s = raw;
    static const QRegularExpression reMin(QStringLiteral("(\\d)m\\s"));
    static const QRegularExpression reSec(QStringLiteral("(\\d)s$"));
    s.replace(QLatin1Char('.'), QLocale().decimalPoint());
    s.replace(reMin, QStringLiteral("\\1 min "));
    s.replace(reSec, QStringLiteral("\\1 s"));
    return s;
}

bool SysProbe::parseZramMmStat(const QString &line, qint64 &origDataBytes, qint64 &comprDataBytes)
{
    const QStringList cols = line.trimmed().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (cols.size() < 2) {
        return false;
    }
    bool ok1 = false;
    bool ok2 = false;
    origDataBytes = cols.at(0).toLongLong(&ok1);
    comprDataBytes = cols.at(1).toLongLong(&ok2);
    return ok1 && ok2;
}

bool SysProbe::parseScxCtlGet(const QString &output, QString &schedulerOut, QString &modeOut)
{
    const QString trimmed = output.trimmed();
    if (trimmed.isEmpty() || trimmed.contains(QLatin1String("no scx scheduler running"), Qt::CaseInsensitive)) {
        schedulerOut.clear();
        modeOut.clear();
        return false;
    }
    static const QRegularExpression re(QStringLiteral("running\\s+(\\S+)\\s+in\\s+(\\S+)\\s+mode"), QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(trimmed);
    if (m.hasMatch()) {
        schedulerOut = m.captured(1);
        modeOut = m.captured(2);
        return true;
    }
    schedulerOut = trimmed;
    modeOut.clear();
    return true;
}

SystemSnapshot SysProbe::collectFast()
{
    SystemSnapshot s;
    s.hostname = QSysInfo::machineHostName();
    s.osPrettyName = QSysInfo::prettyProductName();
    s.kernelVersion = QSysInfo::kernelVersion();
    s.architecture = QSysInfo::currentCpuArchitecture();
    s.desktopEnv = qEnvironmentVariable("XDG_CURRENT_DESKTOP", QStringLiteral("KDE"))
        + QStringLiteral(" (") + qEnvironmentVariable("XDG_SESSION_TYPE", QStringLiteral("wayland")) + QLatin1Char(')');

    const QString upRaw = readTextFile(QStringLiteral("/proc/uptime"));
    if (!upRaw.isEmpty()) {
        s.uptimeText = formatUptime(qint64(upRaw.split(QLatin1Char(' ')).first().toDouble()));
    }

    s.sysVendor = readTextFile(QStringLiteral("/sys/class/dmi/id/sys_vendor"));
    const QString prodVer = readTextFile(QStringLiteral("/sys/class/dmi/id/product_version"));
    const QString prodName = readTextFile(QStringLiteral("/sys/class/dmi/id/product_name"));
    s.productName = (!prodVer.isEmpty() && !prodName.isEmpty() && prodVer != prodName)
        ? QStringLiteral("%1 (%2)").arg(prodVer, prodName)
        : (prodVer.isEmpty() ? prodName : prodVer);
    s.biosVersion = readTextFile(QStringLiteral("/sys/class/dmi/id/bios_version"));
    s.biosDate = readTextFile(QStringLiteral("/sys/class/dmi/id/bios_date"));
    s.boardName = readTextFile(QStringLiteral("/sys/class/dmi/id/board_name"));

    readCpuDetails(s);
    double nvmeTemp = 0.0;
    s.sensors = readAllSensors(s.cpuTempC, nvmeTemp);
    readPowerTelemetry(s.power, false);

    readMemoryBreakdown(s.memory);
    s.memory.zramDiskSizeBytes = readTextFile(QStringLiteral("/sys/block/zram0/disksize")).toLongLong();
    parseZramMmStat(readTextFile(QStringLiteral("/sys/block/zram0/mm_stat")), s.memory.zramOrigDataBytes, s.memory.zramComprDataBytes);

    // Mounts
    QSet<QString> seenBtrfsDevs;
    for (const QStorageInfo &si : QStorageInfo::mountedVolumes()) {
        if (!si.isValid() || !si.isReady()) {
            continue;
        }
        const QString fs = QString::fromUtf8(si.fileSystemType());
        const QString mp = si.rootPath();
        const QString dev = QString::fromUtf8(si.device());
        if (fs == QLatin1String("tmpfs") || fs == QLatin1String("devtmpfs") || fs == QLatin1String("efivarfs")
            || fs.startsWith(QLatin1String("fuse.")) || mp.startsWith(QLatin1String("/tmp/.mount"))) {
            continue;
        }
        if (fs == QLatin1String("btrfs")) {
            if (mp != QLatin1String("/") && mp != QLatin1String("/home")) {
                continue;
            }
            if (seenBtrfsDevs.contains(dev) && mp == QLatin1String("/home")) {
                continue;
            }
            seenBtrfsDevs.insert(dev);
        }
        DiskMountInfo mi;
        mi.mountPoint = mp;
        mi.device = dev;
        mi.fsType = fs;
        mi.totalBytes = si.bytesTotal();
        mi.freeBytes = si.bytesAvailable();
        mi.usedBytes = qMax<qint64>(0, mi.totalBytes - mi.freeBytes);
        mi.usedPercent = mi.totalBytes > 0 ? int((mi.usedBytes * 100) / mi.totalBytes) : 0;
        mi.isBtrfs = (fs == QLatin1String("btrfs"));
        mi.isReadOnly = si.isReadOnly();
        s.mounts.append(mi);
    }

    // Live DRM GPU clocks directly from sysfs
    for (const QString &cardDir : QDir(QStringLiteral("/sys/class/drm")).entryList({QStringLiteral("card[0-9]")}, QDir::Dirs)) {
        const QString base = QStringLiteral("/sys/class/drm/") + cardDir;
        const QString act = readTextFile(base + QStringLiteral("/gt_act_freq_mhz"));
        const QString cur = readTextFile(base + QStringLiteral("/gt_cur_freq_mhz"));
        const QString max = readTextFile(base + QStringLiteral("/gt_max_freq_mhz"));
        const QString boost = readTextFile(base + QStringLiteral("/gt_boost_freq_mhz"));
        if (!cur.isEmpty() || !act.isEmpty()) {
            s.gpuActMhz = act.isEmpty() ? cur.toInt() : act.toInt();
            s.gpuCurMhz = cur.toInt();
            s.gpuMaxMhz = max.toInt();
            s.gpuBoostMhz = boost.toInt();
            break;
        }
    }

    const QString soundCards = readTextFile(QStringLiteral("/proc/asound/cards"));
    if (!soundCards.isEmpty()) {
        s.audioCard = soundCards.split(QLatin1Char('\n')).first().trimmed();
    }

    // Apply static hardware cache if already gathered once
    {
        QMutexLocker lock(&g_cacheMutex);
        if (g_hwCache.populated) {
            s.bootTotalText = g_hwCache.bootTotalText;
            s.bootUserspaceText = g_hwCache.bootUserspaceText;
            s.bootTotalSecs = g_hwCache.bootTotalSecs;
            s.bootBlameTop = g_hwCache.bootBlameTop;
            s.pciDevices = g_hwCache.pciDevices;
            s.usbDevices = g_hwCache.usbDevices;
            s.gpuName = g_hwCache.gpuName;
            s.gpuDriver = g_hwCache.gpuDriver;
            s.gpuOpenGl = g_hwCache.gpuOpenGl;
            s.gpuVulkan = g_hwCache.gpuVulkan;
            s.gpuVramText = g_hwCache.gpuVramText;
            s.vaapiReady = g_hwCache.vaapiReady;
            s.vaapiDriver = g_hwCache.vaapiDriver;
            s.vaapiCodecs = g_hwCache.vaapiCodecs;
        }
    }

    // Config-file checks (instant, no subprocesses)
    const QString home = QDir::homePath();
    const QString vaapiEnv = readTextFile(home + QStringLiteral("/.config/environment.d/vaapi.conf"));
    bool ffVaapi = !vaapiEnv.isEmpty();
    bool ffAv1 = false;
    const QString mozillaBase = QDir(home + QStringLiteral("/.config/mozilla/firefox")).exists()
        ? home + QStringLiteral("/.config/mozilla/firefox")
        : home + QStringLiteral("/.mozilla/firefox");
    for (const QString &prof : QDir(mozillaBase).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString ujs = readTextFile(mozillaBase + QLatin1Char('/') + prof + QStringLiteral("/user.js"));
        if (ujs.contains(QLatin1String("media.ffmpeg.vaapi.enabled"))) {
            ffVaapi = true;
        }
        if (ujs.contains(QLatin1String("\"media.av1.enabled\", false"))) {
            ffAv1 = true;
        }
    }
    s.firefoxVaapiConfigured = ffVaapi;
    s.firefoxAv1Disabled = ffAv1;
    s.earlyoomInstalled = !QStandardPaths::findExecutable(QStringLiteral("earlyoom")).isEmpty();
    s.earlyoomProtectsWayland = readTextFile(QStringLiteral("/etc/default/earlyoom")).contains(QLatin1String("kwin_wayland"));
    const QString wifiConf = readTextFile(QStringLiteral("/etc/NetworkManager/conf.d/wifi-powersave-off.conf"));
    s.wifiPowersaveConfOff = wifiConf.contains(QLatin1String("wifi.powersave")) && wifiConf.contains(QLatin1String("2"));
    const QString baloorc = readTextFile(home + QStringLiteral("/.config/baloofilerc"));
    s.balooExcludesDevDirs = baloorc.contains(QLatin1String("node_modules")) || baloorc.contains(QLatin1String("*node_modules*"));

    buildHealthChecks(s);
    return s;
}

SystemSnapshot SysProbe::collect()
{
    SystemSnapshot s = collectFast();

    // Populate one-time static hardware inventory if not cached yet
    bool needStatic = false;
    {
        QMutexLocker lock(&g_cacheMutex);
        needStatic = !g_hwCache.populated;
    }

    if (needStatic) {
        StaticProbeCache tmp;
        parseBootTimeOutput(runQuick(QStringLiteral("systemd-analyze"), {}), tmp.bootTotalText, tmp.bootUserspaceText, tmp.bootTotalSecs);
        tmp.bootBlameTop = parseBootBlameOutput(runQuick(QStringLiteral("systemd-analyze"), {QStringLiteral("blame")}), 8);

        const QString pciOut = runQuick(QStringLiteral("lspci"), {});
        for (const QString &line : pciOut.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QString slot = line.section(QLatin1Char(' '), 0, 0);
            const QString rest = line.section(QLatin1Char(' '), 1);
            const QString cls = rest.section(QStringLiteral(": "), 0, 0).trimmed();
            const QString desc = rest.section(QStringLiteral(": "), 1).trimmed();
            tmp.pciDevices.append({slot, cls, desc});
            if (tmp.gpuName.isEmpty() && (cls.contains(QLatin1String("VGA")) || cls.contains(QLatin1String("3D")))) {
                tmp.gpuName = desc;
            }
        }

        const QString lspciK = runQuick(QStringLiteral("lspci"), {QStringLiteral("-k")});
        const QStringList kLines = lspciK.split(QLatin1Char('\n'));
        for (int i = 0; i < kLines.size(); ++i) {
            if (kLines.at(i).contains(QLatin1String("VGA compatible controller")) || kLines.at(i).contains(QLatin1String("3D controller"))) {
                for (int j = i + 1; j < qMin(i + 4, kLines.size()); ++j) {
                    if (kLines.at(j).contains(QLatin1String("Kernel driver in use:"))) {
                        tmp.gpuDriver = kLines.at(j).section(QLatin1Char(':'), 1).trimmed();
                        break;
                    }
                }
                break;
            }
        }

        const QString glxOut = runQuick(QStringLiteral("glxinfo"), {QStringLiteral("-B")}, 2000);
        for (const QString &line : glxOut.split(QLatin1Char('\n'))) {
            const QString t = line.trimmed();
            if (t.startsWith(QLatin1String("OpenGL core profile version string:")) || t.startsWith(QLatin1String("OpenGL version string:"))) {
                tmp.gpuOpenGl = t.section(QLatin1Char(':'), 1).trimmed();
            } else if (t.startsWith(QLatin1String("OpenGL renderer string:"))) {
                tmp.gpuName = t.section(QLatin1Char(':'), 1).trimmed();
            } else if (t.startsWith(QLatin1String("Video memory:"))) {
                tmp.gpuVramText = t.section(QLatin1Char(':'), 1).trimmed();
            }
        }

        const QString vkOut = runQuick(QStringLiteral("vulkaninfo"), {QStringLiteral("--summary")}, 2000);
        for (const QString &line : vkOut.split(QLatin1Char('\n'))) {
            if (line.contains(QLatin1String("Vulkan Instance Version:"))) {
                tmp.gpuVulkan = line.section(QLatin1Char(':'), 1).trimmed();
                break;
            }
        }

        const QString vainfoOut = runQuick(QStringLiteral("vainfo"), {}, 2000);
        tmp.vaapiReady = vainfoOut.contains(QLatin1String("VAEntrypointVLD"));
        static const QRegularExpression reDriver(QStringLiteral("Driver version:\\s*(.+)"));
        if (const auto md = reDriver.match(vainfoOut); md.hasMatch()) {
            tmp.vaapiDriver = md.captured(1).remove(QStringLiteral("()")).trimmed();
        }
        tmp.vaapiCodecs = parseVaapiCodecs(vainfoOut);

        const QString usbOut = runQuick(QStringLiteral("lsusb"), {});
        for (const QString &line : usbOut.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            static const QRegularExpression reUsb(QStringLiteral("Bus\\s+(\\d+)\\s+Device\\s+(\\d+):\\s+ID\\s+(\\S+)\\s*(.*)"));
            if (const auto mu = reUsb.match(line); mu.hasMatch()) {
                tmp.usbDevices.append({QStringLiteral("%1:%2").arg(mu.captured(1), mu.captured(2)), mu.captured(3), mu.captured(4).trimmed()});
            }
        }
        tmp.populated = true;

        {
            QMutexLocker lock(&g_cacheMutex);
            g_hwCache = tmp;
        }

        s.bootTotalText = tmp.bootTotalText;
        s.bootUserspaceText = tmp.bootUserspaceText;
        s.bootTotalSecs = tmp.bootTotalSecs;
        s.bootBlameTop = tmp.bootBlameTop;
        s.pciDevices = tmp.pciDevices;
        s.usbDevices = tmp.usbDevices;
        s.gpuName = tmp.gpuName;
        s.gpuDriver = tmp.gpuDriver;
        s.gpuOpenGl = tmp.gpuOpenGl;
        s.gpuVulkan = tmp.gpuVulkan;
        s.gpuVramText = tmp.gpuVramText;
        s.vaapiReady = tmp.vaapiReady;
        s.vaapiDriver = tmp.vaapiDriver;
        s.vaapiCodecs = tmp.vaapiCodecs;
    }

    // Dynamic lightweight probes
    double unusedPkg = 0.0, nvmeTemp = 0.0;
    Q_UNUSED(unusedPkg);
    for (const SensorReading &sr : s.sensors) {
        if (sr.label.startsWith(QLatin1String("nvme")) && nvmeTemp <= 0.0) {
            nvmeTemp = sr.tempC;
        }
    }

    s.powerProfile = runQuick(QStringLiteral("powerprofilesctl"), {QStringLiteral("get")});
    readPowerTelemetry(s.power, true);

    const QString lsblkOut = runQuick(QStringLiteral("lsblk"), {QStringLiteral("-d"), QStringLiteral("-n"), QStringLiteral("-P"), QStringLiteral("-o"), QStringLiteral("NAME,MODEL,TRAN,ROTA,SIZE")});
    for (const QString &line : lsblkOut.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        auto extractField = [&](const QString &k) {
            QRegularExpression re(k + QStringLiteral("=\"([^\"]*)\""));
            const auto m = re.match(line);
            return m.hasMatch() ? m.captured(1).trimmed() : QString();
        };
        const QString name = extractField(QStringLiteral("NAME"));
        const QString model = extractField(QStringLiteral("MODEL"));
        if (name.isEmpty() || name.startsWith(QLatin1String("zram")) || name.startsWith(QLatin1String("loop"))) {
            continue;
        }
        PhysicalDiskInfo pdi;
        pdi.name = name;
        pdi.model = model.isEmpty() ? name : model;
        pdi.transport = extractField(QStringLiteral("TRAN")).toUpper();
        pdi.rotational = (extractField(QStringLiteral("ROTA")) == QLatin1String("1"));
        pdi.sizeText = extractField(QStringLiteral("SIZE"));
        if (name.startsWith(QLatin1String("nvme")) && nvmeTemp > 0.0) {
            pdi.tempC = nvmeTemp;
        }
        s.physicalDisks.append(pdi);
    }

    s.scxAvailable = !QStandardPaths::findExecutable(QStringLiteral("scxctl")).isEmpty();
    if (s.scxAvailable) {
        parseScxCtlGet(runQuick(QStringLiteral("scxctl"), {QStringLiteral("get")}), s.scxScheduler, s.scxMode);
    }

    // Single batched systemctl show call replaces 6 individual systemctl spawns
    const QString batchSys = runQuick(QStringLiteral("systemctl"), {
        QStringLiteral("show"),
        QStringLiteral("--property=Id,UnitFileState,ActiveState"),
        QStringLiteral("scx_loader.service"),
        QStringLiteral("earlyoom.service"),
        QStringLiteral("NetworkManager-wait-online.service"),
        QStringLiteral("fstrim.timer"),
        QStringLiteral("ufw.service"),
        QStringLiteral("firewalld.service"),
    });
    for (const QString &block : batchSys.split(QStringLiteral("\n\n"), Qt::SkipEmptyParts)) {
        QString id, ufs, act;
        for (const QString &line : block.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            if (line.startsWith(QLatin1String("Id="))) {
                id = line.mid(3).trimmed();
            } else if (line.startsWith(QLatin1String("UnitFileState="))) {
                ufs = line.mid(14).trimmed();
            } else if (line.startsWith(QLatin1String("ActiveState="))) {
                act = line.mid(12).trimmed();
            }
        }
        const bool en = (ufs == QLatin1String("enabled") || ufs == QLatin1String("enabled-runtime"));
        const bool on = (act == QLatin1String("active"));
        if (id == QLatin1String("scx_loader.service")) {
            s.scxLoaderEnabled = en;
        } else if (id == QLatin1String("earlyoom.service")) {
            s.earlyoomActive = on;
            s.earlyoomEnabled = en;
        } else if (id == QLatin1String("NetworkManager-wait-online.service")) {
            s.waitOnlineEnabled = en;
        } else if (id == QLatin1String("fstrim.timer")) {
            s.fstrimTimerEnabled = en;
        } else if (id == QLatin1String("ufw.service") && on) {
            s.firewallActive = true;
            s.firewallName = QStringLiteral("UFW");
        } else if (id == QLatin1String("firewalld.service") && on && !s.firewallActive) {
            s.firewallActive = true;
            s.firewallName = QStringLiteral("firewalld");
        }
    }

    s.pipewireActive = runQuick(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("is-active"), QStringLiteral("pipewire.socket")}) == QLatin1String("active");

    const QString iwDev = runQuick(QStringLiteral("iw"), {QStringLiteral("dev")});
    static const QRegularExpression reIface(QStringLiteral("Interface\\s+(\\S+)"));
    if (const auto mIf = reIface.match(iwDev); mIf.hasMatch()) {
        s.hasWifi = true;
        const QString psOut = runQuick(QStringLiteral("iw"), {QStringLiteral("dev"), mIf.captured(1), QStringLiteral("get"), QStringLiteral("power_save")});
        // iw prints "Power save: on" / "Power save: off"
        s.wifiPowerSaveOn = psOut.trimmed().endsWith(QLatin1String(": on"), Qt::CaseInsensitive);
    }

    const QString balooStatus = runQuick(QStringLiteral("balooctl6"), {QStringLiteral("status")});
    // "Baloo File Indexer is running" + not suspended. "is not running",
    // "disabled" and "Suspended" all mean it is not indexing right now.
    s.balooRunning = balooStatus.contains(QLatin1String("is running"), Qt::CaseInsensitive)
        && !balooStatus.contains(QLatin1String("not running"), Qt::CaseInsensitive)
        && !balooStatus.contains(QLatin1String("suspended"), Qt::CaseInsensitive);
    s.balooIndexBytes = DiskScanner::directorySize(QDir::homePath() + QStringLiteral("/.local/share/baloo"));

    s.snapperPresent = !QStandardPaths::findExecutable(QStringLiteral("snapper")).isEmpty() && QFileInfo::exists(QStringLiteral("/etc/snapper/configs/root"));
    if (s.snapperPresent) {
        const QString snapList = runQuick(QStringLiteral("snapper"), {QStringLiteral("--csvout"), QStringLiteral("list")});
        if (!snapList.isEmpty()) {
            const QStringList lines = snapList.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            s.snapperCount = qMax(0, lines.size() - 2);
        }
    }

    const QString failedSys = runQuick(QStringLiteral("systemctl"), {QStringLiteral("--failed"), QStringLiteral("--no-legend"), QStringLiteral("--plain")});
    s.failedUnits = parseFailedUnits(failedSys, false);
    const QString failedUser = runQuick(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("--failed"), QStringLiteral("--no-legend"), QStringLiteral("--plain")});
    s.failedUnits += parseFailedUnits(failedUser, true);
    const QString errLogs = runQuick(QStringLiteral("journalctl"), {QStringLiteral("-b"), QStringLiteral("-p"), QStringLiteral("err"), QStringLiteral("--no-pager"), QStringLiteral("-o"), QStringLiteral("short"), QStringLiteral("-n"), QStringLiteral("300")});
    s.recentBootErrors = parseBootErrors(errLogs);

    s.fullProbe = true;
    buildHealthChecks(s);
    return s;
}

} // namespace KTune
