// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "tunecontroller.h"
#include "pathguard.h"

#include <KLocalizedString>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QMimeDatabase>
#include <QProcess>
#include <QRandomGenerator>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QtConcurrent>

using namespace KTune;

namespace
{

QString fmtSize(qint64 bytes)
{
    return QLocale().formattedDataSize(qMax<qint64>(0, bytes));
}

QString fmtNum(double v, int decimals = 1)
{
    return QLocale().toString(v, 'f', decimals);
}

QString fmtTemp(double celsius)
{
    return celsius > 0.0 ? i18nc("temperature", "%1 °C", fmtNum(celsius, 0)) : i18nc("fallback", "Not available");
}

QString fmtMs(int ms)
{
    return ms >= 1000 ? i18nc("duration", "%1 s", fmtNum(ms / 1000.0)) : i18nc("duration", "%1 ms", ms);
}

QString batteryStatusLabel(const QString &raw)
{
    if (raw == QLatin1String("Charging")) {
        return i18nc("battery", "charging");
    }
    if (raw == QLatin1String("Discharging")) {
        return i18nc("battery", "in use");
    }
    if (raw == QLatin1String("Full")) {
        return i18nc("battery", "full");
    }
    if (raw == QLatin1String("Not charging")) {
        return i18nc("battery", "plugged in, not charging");
    }
    return raw.isEmpty() ? i18nc("fallback", "Not available") : raw;
}

// Entries are stored with a stable id; only the label is translated.
QString actionLabel(const QString &action)
{
    if (action == QLatin1String("Manual Clean")) {
        return i18nc("activity", "Cleanup");
    }
    if (action == QLatin1String("Quick Clean")) {
        return i18nc("activity", "Quick clean");
    }
    if (action == QLatin1String("Autopilot")) {
        return i18nc("activity", "Automatic cleanup");
    }
    if (action == QLatin1String("Boost Rollback")) {
        return i18nc("activity", "Previous settings restored");
    }
    if (action.startsWith(QLatin1String("Boost: "))) {
        return i18nc("activity", "Performance profile");
    }
    return action;
}

QString fileIconName(const DiskConsumer &dc)
{
    if (dc.isDir) {
        return QStringLiteral("folder");
    }
    const QMimeType mt = QMimeDatabase().mimeTypeForFile(dc.path, QMimeDatabase::MatchExtension);
    return mt.isDefault() ? QStringLiteral("text-x-generic") : mt.iconName();
}

QString naOr(const QString &v)
{
    return v.trimmed().isEmpty() ? i18nc("fallback", "Not available") : v;
}

QString cleanSummary(const CleanResult &res)
{
    if (res.aborted) {
        return res.errors.value(0);
    }
    QString text;
    if (res.dryRun) {
        text = i18nc("clean summary", "Simulation: %1 would be freed. Nothing was changed.", fmtSize(res.freedBytes));
        if (res.movedToTrash > 0) {
            text += QLatin1Char(' ')
                + i18ncp("clean summary", "%1 item (%2) would go to the Trash.", "%1 items (%2) would go to the Trash.", res.movedToTrash,
                         fmtSize(res.trashedBytes));
        }
    } else if (res.ok) {
        text = res.freedBytes > 0 || res.movedToTrash == 0
            ? i18ncp("clean summary", "%2 freed in %1 item.", "%2 freed in %1 items.", res.removedTargets, fmtSize(res.freedBytes))
            : QString();
        if (res.movedToTrash > 0) {
            text += (text.isEmpty() ? QString() : QStringLiteral(" "))
                + i18ncp("clean summary", "%1 item (%2) moved to the Trash: restore it from there if needed; the space is freed when you empty the Trash.",
                         "%1 items (%2) moved to the Trash: restore them from there if needed; the space is freed when you empty the Trash.",
                         res.movedToTrash, fmtSize(res.trashedBytes));
        }
    } else {
        text = i18ncp("clean summary", "%2 freed, but there was %1 problem. See the details below.",
                      "%2 freed, but there were %1 problems. See the details below.", res.errors.size(), fmtSize(res.freedBytes));
    }
    if (res.skipped > 0) {
        text += QLatin1Char(' ')
            + i18ncp("clean summary", "%1 item was skipped because it is in use or protected.", "%1 items were skipped because they are in use or protected.",
                     res.skipped);
    }
    return text;
}

QString cleanLog(const CleanResult &res)
{
    return res.errors.isEmpty() || res.aborted ? res.log : res.errors.join(QLatin1Char('\n')) + QStringLiteral("\n\n") + res.log;
}

QVariantList consumersToVariant(const QList<DiskConsumer> &list, const PathGuard &guard)
{
    QVariantList out;
    out.reserve(list.size());
    for (const DiskConsumer &dc : list) {
        const PathVerdict v = guard.classify(dc.path);
        out.append(QVariantMap{
            {QStringLiteral("risk"), int(v.risk)},
            {QStringLiteral("reason"), v.reason},
            {QStringLiteral("path"), dc.path},
            {QStringLiteral("name"), dc.name},
            {QStringLiteral("bytes"), dc.bytes},
            {QStringLiteral("sizeText"), fmtSize(dc.bytes)},
            {QStringLiteral("isDir"), dc.isDir},
            {QStringLiteral("iconName"), fileIconName(dc)},
            {QStringLiteral("ageDays"), dc.ageDays},
            {QStringLiteral("kind"), dc.kind},
            {QStringLiteral("modifiedText"), QLocale().toString(dc.lastModified, QLocale::ShortFormat)},
        });
    }
    return out;
}

QVariantList duplicatesToVariant(const QList<DuplicateGroup> &groups, const PathGuard &guard)
{
    QVariantList out;
    for (const DuplicateGroup &g : groups) {
        QVariantList files;
        for (int i = 0; i < g.files.size(); ++i) {
            const QString &f = g.files.at(i);
            const QFileInfo fi(f);
            const PathVerdict v = guard.classify(f);
            files.append(QVariantMap{
                {QStringLiteral("path"), f},
                {QStringLiteral("dir"), fi.absolutePath()},
                {QStringLiteral("name"), fi.fileName()},
                {QStringLiteral("modifiedText"), QLocale().toString(fi.lastModified(), QLocale::ShortFormat)},
                {QStringLiteral("risk"), int(v.risk)},
                {QStringLiteral("reason"), v.reason},
                {QStringLiteral("suggestedKeeper"), i == 0},
            });
        }
        out.append(QVariantMap{
            {QStringLiteral("hash"), g.hashHex},
            {QStringLiteral("fileSize"), g.fileSize},
            {QStringLiteral("sizeText"), fmtSize(g.fileSize)},
            {QStringLiteral("reclaimBytes"), g.reclaimableBytes},
            {QStringLiteral("reclaimText"), fmtSize(g.reclaimableBytes)},
            {QStringLiteral("name"), QFileInfo(g.files.value(0)).fileName()},
            {QStringLiteral("paths"), g.files},
            {QStringLiteral("files"), files},
            {QStringLiteral("keeperPath"), g.files.value(0)},
        });
    }
    return out;
}

QVariantList startupToVariant(const QList<StartupItem> &startups)
{
    QVariantList startupVars;
    for (const StartupItem &si : startups) {
        startupVars.append(QVariantMap{
            {QStringLiteral("id"), si.id},
            {QStringLiteral("name"), si.name},
            {QStringLiteral("description"), si.description},
            {QStringLiteral("exec"), si.exec},
            {QStringLiteral("iconName"), si.iconName},
            {QStringLiteral("sourceKind"), si.sourceKind},
            {QStringLiteral("filePath"), si.filePath},
            {QStringLiteral("enabled"), si.enabled},
            {QStringLiteral("active"), si.active},
            {QStringLiteral("memoryBytes"), si.memoryBytes},
            {QStringLiteral("memoryText"), si.memoryBytes > 0 ? fmtSize(si.memoryBytes) : QString()},
            {QStringLiteral("bootImpactMs"), si.bootImpactMs},
            {QStringLiteral("bootImpactText"), si.bootImpactMs > 0 ? fmtMs(si.bootImpactMs) : QString()},
            {QStringLiteral("requiresRoot"), si.requiresRoot},
            {QStringLiteral("essentialWarning"), si.essentialWarning},
        });
    }
    return startupVars;
}

} // namespace

TuneController::TuneController(bool autoScan, bool mockMode, QObject *parent)
    : QObject(parent)
    , m_mockMode(mockMode)
{
    m_pool.setMaxThreadCount(4);
    m_sampler = std::make_shared<ProcessSampler>();
    m_procTimer.setInterval(m_liveIntervalMs);
    QObject::connect(&m_procTimer, &QTimer::timeout, this, [this]() {
        refreshProcesses();
    });
    loadAutopilotState();
    loadBoostState();
    loadOsHistory();
    if (autoScan) {
        refreshAll();
    }
}

TuneController::~TuneController()
{
    m_cancel.store(true);
    m_pool.waitForDone();
}

QString TuneController::formatBytes(qint64 bytes) const
{
    return fmtSize(bytes);
}

void TuneController::setBusy(bool b, const QString &msg, bool cancellable)
{
    m_busy = b;
    m_busyCancellable = b && cancellable;
    m_busyMessage = msg;
    Q_EMIT busyChanged();
}

void TuneController::finishScan()
{
    setBusy(false);
    if (m_cancel.exchange(false)) {
        showBanner(i18nc("banner", "Scan cancelled. The lists may be incomplete."), QStringLiteral("information"));
    }
}

void TuneController::showBanner(const QString &msg, const QString &type)
{
    m_lastBannerMsg = msg;
    m_lastBannerType = type;
    Q_EMIT bannerChanged();
}

void TuneController::clearBanner()
{
    showBanner({}, {});
}

void TuneController::showSimulated(const QString &what)
{
    showBanner(i18nc("mock", "Simulation, nothing was changed: %1", what), QStringLiteral("information"));
}

void TuneController::showOutcome(const ActionOutcome &r, const QString &successText)
{
    if (r.ok) {
        showBanner(successText.isEmpty() ? r.message : successText);
    } else {
        showBanner(r.message, r.cancelled ? QStringLiteral("warning") : QStringLiteral("error"));
    }
}

void TuneController::cancelScan()
{
    m_cancel.store(true);
}

void TuneController::applySystemSnapshot(const SystemSnapshot &s)
{
    m_lastSys = s;
    const MemoryBreakdown &mb = s.memory;
    const PowerTelemetry &pt = s.power;
    const double zramRatio = mb.zramComprDataBytes > 0 ? double(mb.zramOrigDataBytes) / double(mb.zramComprDataBytes) : 0.0;

    // Current draw when the hardware reports it, otherwise the power source.
    QString powerHeadline;
    if (pt.cpuPackageWatts > 0.0) {
        powerHeadline = i18nc("power", "%1 W", fmtNum(pt.cpuPackageWatts));
    } else if (pt.batteryRateW > 0.0) {
        powerHeadline = i18nc("power", "%1 W", fmtNum(pt.batteryRateW));
    } else {
        powerHeadline = pt.hasBattery && !pt.acOnline ? i18nc("power", "on battery") : i18nc("power", "plugged in");
    }

    m_systemMap = {
        {QStringLiteral("hostname"), s.hostname},
        {QStringLiteral("osPrettyName"), s.osPrettyName},
        {QStringLiteral("kernelVersion"), s.kernelVersion},
        {QStringLiteral("architecture"), s.architecture},
        {QStringLiteral("uptimeText"), s.uptimeText},
        {QStringLiteral("desktopEnv"), s.desktopEnv},
        {QStringLiteral("sysVendor"), naOr(s.sysVendor)},
        {QStringLiteral("productName"), naOr(s.productName)},
        {QStringLiteral("biosVersion"), naOr(s.biosVersion)},
        {QStringLiteral("biosDate"), naOr(s.biosDate)},
        {QStringLiteral("boardName"), naOr(s.boardName)},
        {QStringLiteral("cpuVendor"), naOr(s.cpuVendor)},
        {QStringLiteral("cpuModel"), naOr(s.cpuModel)},
        {QStringLiteral("cpuFamilyModelStepping"), naOr(s.cpuFamilyModelStepping)},
        {QStringLiteral("cpuMicrocode"), naOr(s.cpuMicrocode)},
        {QStringLiteral("cpuBogoMips"), naOr(s.cpuBogoMips)},
        {QStringLiteral("cpuAddressSizes"), naOr(s.cpuAddressSizes)},
        {QStringLiteral("cpuDriver"), naOr(s.cpuDriver)},
        {QStringLiteral("cpuCores"), s.cpuCores},
        {QStringLiteral("cpuThreads"), s.cpuThreads},
        {QStringLiteral("cpuCurMhz"), int(s.cpuCurMhz)},
        {QStringLiteral("cpuMinMhz"), int(s.cpuMinMhz)},
        {QStringLiteral("cpuMaxMhz"), int(s.cpuMaxMhz)},
        {QStringLiteral("cpuPerCoreMhzText"), naOr(s.cpuPerCoreMhzText)},
        {QStringLiteral("cpuL1Cache"), naOr(s.cpuL1Cache)},
        {QStringLiteral("cpuL2Cache"), naOr(s.cpuL2Cache)},
        {QStringLiteral("cpuL3Cache"), naOr(s.cpuL3Cache)},
        {QStringLiteral("virtualization"), naOr(s.virtualization)},
        {QStringLiteral("cpuSmtActive"), s.cpuSmtActive},
        {QStringLiteral("cpuTurboEnabled"), s.cpuTurboEnabled},
        {QStringLiteral("cpuTempC"), s.cpuTempC},
        {QStringLiteral("cpuTempText"), fmtTemp(s.cpuTempC)},
        {QStringLiteral("cpuGovernor"), naOr(s.cpuGovernor)},
        {QStringLiteral("cpuAvailGovernors"), naOr(s.cpuAvailGovernors)},
        {QStringLiteral("cpuEpp"), naOr(s.cpuEpp)},
        {QStringLiteral("cpuAvailEpp"), naOr(s.cpuAvailEpp)},
        {QStringLiteral("cpuVulnerabilities"), naOr(s.cpuVulnerabilities)},
        {QStringLiteral("cpuFlags"), s.cpuFlags.join(QStringLiteral(" "))},
        {QStringLiteral("powerProfile"), s.powerProfile},
        {QStringLiteral("powerProfileText"), Optimizer::powerProfileLabel(s.powerProfile)},
        {QStringLiteral("gpuName"), naOr(s.gpuName)},
        {QStringLiteral("gpuDriver"), naOr(s.gpuDriver)},
        {QStringLiteral("gpuOpenGl"), naOr(s.gpuOpenGl)},
        {QStringLiteral("gpuVulkan"), naOr(s.gpuVulkan)},
        {QStringLiteral("gpuVramText"), naOr(s.gpuVramText)},
        {QStringLiteral("gpuActMhz"), s.gpuActMhz},
        {QStringLiteral("gpuCurMhz"), s.gpuCurMhz},
        {QStringLiteral("gpuMaxMhz"), s.gpuMaxMhz},
        {QStringLiteral("gpuBoostMhz"), s.gpuBoostMhz},
        {QStringLiteral("audioCard"), naOr(s.audioCard)},
        {QStringLiteral("pipewireActive"), s.pipewireActive},
        {QStringLiteral("acOnline"), pt.acOnline},
        {QStringLiteral("hasBattery"), pt.hasBattery},
        {QStringLiteral("batteryStatus"), batteryStatusLabel(pt.batteryStatus)},
        {QStringLiteral("batteryCharging"), pt.batteryStatus == QLatin1String("Charging")},
        {QStringLiteral("batteryCapacityPct"), pt.batteryCapacityPct},
        {QStringLiteral("batteryHealthPct"), int(pt.batteryHealthPct + 0.5)},
        {QStringLiteral("batteryFullWh"), fmtNum(pt.batteryFullWh)},
        {QStringLiteral("batteryDesignWh"), fmtNum(pt.batteryDesignWh)},
        {QStringLiteral("batteryEnergyNowWh"), fmtNum(pt.batteryEnergyNowWh)},
        {QStringLiteral("batteryVoltageV"), QString::number(pt.batteryVoltageV, 'f', 2)},
        {QStringLiteral("batteryCycles"), pt.batteryCycles},
        {QStringLiteral("batteryRateW"), fmtNum(pt.batteryRateW)},
        {QStringLiteral("batteryModel"), naOr(pt.batteryModel)},
        {QStringLiteral("batteryTech"), naOr(pt.batteryTech)},
        {QStringLiteral("raplPl1Watts"), pt.raplPl1Watts},
        {QStringLiteral("raplPl2Watts"), pt.raplPl2Watts},
        {QStringLiteral("powerHeadline"), powerHeadline},
        {QStringLiteral("ramTotalBytes"), mb.totalBytes},
        {QStringLiteral("ramUsedBytes"), mb.activeAppBytes},
        {QStringLiteral("ramTotalText"), fmtSize(mb.totalBytes)},
        {QStringLiteral("ramUsedText"), fmtSize(mb.activeAppBytes)},
        {QStringLiteral("ramAvailText"), fmtSize(mb.availableBytes)},
        {QStringLiteral("ramRatio"), mb.totalBytes > 0 ? double(mb.activeAppBytes) / double(mb.totalBytes) : 0.0},
        {QStringLiteral("zramDiskSizeText"), fmtSize(mb.zramDiskSizeBytes)},
        {QStringLiteral("zramOrigText"), fmtSize(mb.zramOrigDataBytes)},
        {QStringLiteral("zramComprText"), fmtSize(mb.zramComprDataBytes)},
        {QStringLiteral("zramRatioText"), zramRatio > 0.0 ? QStringLiteral("%1x").arg(zramRatio, 0, 'f', 1) : QStringLiteral("0x")},
        {QStringLiteral("swappiness"), mb.swappiness},
        {QStringLiteral("bootTotalText"), SysProbe::displayDuration(s.bootTotalText)},
        {QStringLiteral("bootUserspaceText"), SysProbe::displayDuration(s.bootUserspaceText)},
        {QStringLiteral("bootTotalSecs"), s.bootTotalSecs},
        {QStringLiteral("scxScheduler"), s.scxScheduler},
        {QStringLiteral("scxMode"), s.scxMode},
        {QStringLiteral("scxLoaderEnabled"), s.scxLoaderEnabled},
        {QStringLiteral("earlyoomActive"), s.earlyoomActive},
        {QStringLiteral("earlyoomInstalled"), s.earlyoomInstalled},
        {QStringLiteral("earlyoomProtectsWayland"), s.earlyoomProtectsWayland},
        {QStringLiteral("waitOnlineEnabled"), s.waitOnlineEnabled},
        {QStringLiteral("wifiPowerSaveOn"), s.wifiPowerSaveOn},
        {QStringLiteral("wifiPowersaveConfOff"), s.wifiPowersaveConfOff},
        {QStringLiteral("hasWifi"), s.hasWifi},
        {QStringLiteral("scxAvailable"), s.scxAvailable},
        {QStringLiteral("fullProbe"), s.fullProbe},
        {QStringLiteral("fstrimTimerEnabled"), s.fstrimTimerEnabled},
        {QStringLiteral("firewallActive"), s.firewallActive},
        {QStringLiteral("firewallName"), s.firewallName},
        {QStringLiteral("vaapiReady"), s.vaapiReady},
        {QStringLiteral("vaapiDriver"), naOr(s.vaapiDriver)},
        {QStringLiteral("firefoxVaapiConfigured"), s.firefoxVaapiConfigured},
        {QStringLiteral("firefoxAv1Disabled"), s.firefoxAv1Disabled},
        {QStringLiteral("balooRunning"), s.balooRunning},
        {QStringLiteral("balooIndexText"), fmtSize(s.balooIndexBytes)},
        {QStringLiteral("balooExcludesDevDirs"), s.balooExcludesDevDirs},
        {QStringLiteral("snapperPresent"), s.snapperPresent},
        {QStringLiteral("snapperCount"), s.snapperCount},
        {QStringLiteral("healthScore"), s.healthScore},
    };

    const double tot = mb.totalBytes > 0 ? double(mb.totalBytes) : 1.0;
    m_memBreakdownMap = {
        {QStringLiteral("totalText"), fmtSize(mb.totalBytes)},
        {QStringLiteral("activeText"), fmtSize(mb.activeAppBytes)},
        {QStringLiteral("cacheText"), fmtSize(mb.cacheReclaimBytes)},
        {QStringLiteral("freeText"), fmtSize(mb.freeBytes)},
        {QStringLiteral("availText"), fmtSize(mb.availableBytes)},
        {QStringLiteral("zramOrigText"), fmtSize(mb.zramOrigDataBytes)},
        {QStringLiteral("zramComprText"), fmtSize(mb.zramComprDataBytes)},
        {QStringLiteral("activeRatio"), qBound(0.0, double(mb.activeAppBytes) / tot, 1.0)},
        {QStringLiteral("cacheRatio"), qBound(0.0, double(mb.cacheReclaimBytes) / tot, 1.0)},
        {QStringLiteral("freeRatio"), qBound(0.0, double(mb.freeBytes) / tot, 1.0)},
    };

    m_physicalDisksList.clear();
    for (const PhysicalDiskInfo &pd : s.physicalDisks) {
        m_physicalDisksList.append(QVariantMap{
            {QStringLiteral("name"), pd.name},
            {QStringLiteral("model"), pd.model},
            {QStringLiteral("transport"), pd.transport},
            {QStringLiteral("mediaType"), pd.rotational ? i18nc("drive type", "Hard disk") : i18nc("drive type", "SSD")},
            {QStringLiteral("sizeText"), pd.sizeText},
            {QStringLiteral("tempText"), pd.tempC > 0.0 ? fmtTemp(pd.tempC) : QStringLiteral("—")},
        });
    }

    m_mountsList.clear();
    for (const DiskMountInfo &m : s.mounts) {
        m_mountsList.append(QVariantMap{
            {QStringLiteral("mountPoint"), m.mountPoint},
            {QStringLiteral("device"), m.device},
            {QStringLiteral("fsType"), m.fsType},
            {QStringLiteral("totalText"), fmtSize(m.totalBytes)},
            {QStringLiteral("freeText"), fmtSize(m.freeBytes)},
            {QStringLiteral("usedText"), fmtSize(m.usedBytes)},
            {QStringLiteral("usedPercent"), m.usedPercent},
            {QStringLiteral("ratio"), m.totalBytes > 0 ? double(m.usedBytes) / double(m.totalBytes) : 0.0},
            {QStringLiteral("isBtrfs"), m.isBtrfs},
            {QStringLiteral("isReadOnly"), m.isReadOnly},
        });
    }

    m_bootBlameList.clear();
    for (const BootBlameEntry &b : s.bootBlameTop) {
        m_bootBlameList.append(QVariantMap{
            {QStringLiteral("unit"), b.unit},
            {QStringLiteral("durationMs"), b.durationMs},
            {QStringLiteral("durationText"), fmtMs(b.durationMs)},
        });
    }

    m_healthChecksList.clear();
    for (const HealthCheckItem &c : s.checks) {
        m_healthChecksList.append(QVariantMap{
            {QStringLiteral("id"), c.id},
            {QStringLiteral("title"), c.title},
            {QStringLiteral("statusText"), c.statusText},
            {QStringLiteral("detailText"), c.detailText},
            {QStringLiteral("category"), c.category},
            {QStringLiteral("healthy"), c.healthy},
            {QStringLiteral("actionable"), c.actionable},
            {QStringLiteral("actionId"), c.actionId},
        });
    }

    m_sensorsList.clear();
    for (const SensorReading &sr : s.sensors) {
        m_sensorsList.append(QVariantMap{
            {QStringLiteral("label"), sr.label},
            {QStringLiteral("tempC"), sr.tempC},
            {QStringLiteral("tempText"), fmtTemp(sr.tempC)},
        });
    }

    m_vaapiCodecsList.clear();
    for (const VaapiCodecSupport &vc : s.vaapiCodecs) {
        m_vaapiCodecsList.append(QVariantMap{
            {QStringLiteral("codec"), vc.codec},
            {QStringLiteral("decode"), vc.decode},
            {QStringLiteral("encode"), vc.encode},
        });
    }

    m_pciList.clear();
    for (const PciDeviceInfo &pd : s.pciDevices) {
        m_pciList.append(QVariantMap{
            {QStringLiteral("slot"), pd.slot},
            {QStringLiteral("deviceClass"), pd.deviceClass},
            {QStringLiteral("description"), pd.description},
        });
    }

    m_usbList.clear();
    for (const UsbDeviceInfo &ud : s.usbDevices) {
        m_usbList.append(QVariantMap{
            {QStringLiteral("busDevice"), ud.busDevice},
            {QStringLiteral("usbId"), ud.usbId},
            {QStringLiteral("description"), ud.description},
        });
    }

    m_failedUnitsList.clear();
    for (const FailedUnit &u : s.failedUnits) {
        m_failedUnitsList.append(QVariantMap{
            {QStringLiteral("unit"), u.unit},
            {QStringLiteral("description"), u.description},
            {QStringLiteral("userScope"), u.userScope},
        });
    }

    m_bootErrorsList.clear();
    for (const BootLogError &e : s.recentBootErrors) {
        m_bootErrorsList.append(QVariantMap{
            {QStringLiteral("time"), e.time},
            {QStringLiteral("source"), e.source},
            {QStringLiteral("message"), e.message},
            {QStringLiteral("count"), e.count},
        });
    }

    Q_EMIT systemChanged();
}

void TuneController::applyNetworkSnapshot(const NetworkSnapshot &n)
{
    m_networkMap = {
        {QStringLiteral("activeIface"), n.activeIface},
        {QStringLiteral("activeSsid"), n.activeSsid},
        {QStringLiteral("wifiChip"), naOr(n.wifiChip)},
        {QStringLiteral("signalDbm"), n.signalDbm},
        {QStringLiteral("signalPct"), n.signalPct},
        {QStringLiteral("freqMhz"), n.freqMhz},
        {QStringLiteral("bandText"), n.bandText},
        {QStringLiteral("bitrateText"), n.bitrateText},
        {QStringLiteral("regCountryGlobal"), n.regCountryGlobal},
        {QStringLiteral("regCountryPhy"), n.regCountryPhy},
        {QStringLiteral("powerSaveOn"), n.powerSaveOn},
        {QStringLiteral("ipv4Address"), n.ipv4Address},
        {QStringLiteral("ipv6Address"), n.ipv6Address},
        {QStringLiteral("gateway"), n.gateway},
        {QStringLiteral("dnsText"), n.activeDnsServers.join(QStringLiteral(", "))},
        {QStringLiteral("dotActive"), n.dotActive},
        {QStringLiteral("firewallActive"), n.firewallActive},
        {QStringLiteral("firewallName"), n.firewallName},
    };

    m_wifiProfilesList.clear();
    for (const WifiProfileAudit &wa : n.wifiProfiles) {
        m_wifiProfilesList.append(QVariantMap{
            {QStringLiteral("name"), wa.name},
            {QStringLiteral("active"), wa.active},
            {QStringLiteral("ipv4Dns"), wa.ipv4Dns.isEmpty() ? QStringLiteral("Auto (DHCP)") : wa.ipv4Dns},
            {QStringLiteral("ipv6Method"), wa.ipv6Method},
            {QStringLiteral("dotMode"), wa.dotMode},
            {QStringLiteral("ignoreAutoDns"), wa.ignoreAutoDns},
            {QStringLiteral("hasIssue"), wa.hasIssue},
            {QStringLiteral("issueNote"), wa.issueNote},
        });
    }

    m_listeningPortsList.clear();
    for (const ListeningPort &lp : n.listeningPorts) {
        m_listeningPortsList.append(QVariantMap{
            {QStringLiteral("proto"), lp.proto},
            {QStringLiteral("address"), lp.address},
            {QStringLiteral("port"), lp.port},
            {QStringLiteral("exposure"), lp.exposure},
        });
    }

    Q_EMIT networkChanged();
}

void TuneController::applyCleanTargets(const QList<CleanTarget> &targets)
{
    m_targets = targets;
    m_cleanList.clear();
    m_totalReclaimableBytes = 0;

    // The defaults apply once; later scans keep what the user chose, even "nothing".
    const bool firstLoad = !m_targetsLoaded;
    m_targetsLoaded = true;
    QSet<QString> newSel;
    for (const CleanTarget &t : m_targets) {
        m_totalReclaimableBytes += t.bytes;
        const bool sel = firstLoad ? t.defaultSelected : m_selectedIds.contains(t.id);
        if (sel) {
            newSel.insert(t.id);
        }
        m_cleanList.append(QVariantMap{
            {QStringLiteral("id"), t.id},
            {QStringLiteral("title"), t.title},
            {QStringLiteral("subtitle"), t.subtitle},
            {QStringLiteral("category"), t.category},
            {QStringLiteral("safety"), int(t.safety)},
            {QStringLiteral("requiresRoot"), t.requiresRoot},
            {QStringLiteral("bytes"), t.bytes},
            {QStringLiteral("sizeText"), t.bytes > 0 ? fmtSize(t.bytes) : i18ncp("clean target", "%1 item", "%1 items", t.itemCount)},
            {QStringLiteral("itemCount"), t.itemCount},
            {QStringLiteral("paths"), t.paths},
            {QStringLiteral("useTrash"), t.useTrash},
            {QStringLiteral("removeEntries"), t.removeEntries},
        });
    }
    m_selectedIds = newSel;
    Q_EMIT cleanTargetsChanged();
    Q_EMIT selectionChanged();
}

void TuneController::applyProcessList(const QList<ProcessEntry> &procs)
{
    m_processesList.clear();
    for (const ProcessEntry &pe : procs) {
        const qint64 ioTot = pe.ioReadBytes + pe.ioWriteBytes;
        m_processesList.append(QVariantMap{
            {QStringLiteral("pid"), pe.pid},
            {QStringLiteral("name"), pe.name},
            {QStringLiteral("commandLine"), pe.commandLine},
            {QStringLiteral("rssBytes"), pe.rssBytes},
            {QStringLiteral("rssText"), fmtSize(pe.rssBytes)},
            {QStringLiteral("cpuPercent"), pe.cpuPercent},
            {QStringLiteral("cpuText"), i18nc("percentage", "%1%", fmtNum(pe.cpuPercent))},
            {QStringLiteral("ioBytes"), ioTot},
            {QStringLiteral("ioText"), ioTot > 0 ? fmtSize(ioTot) : QStringLiteral("—")},
            {QStringLiteral("ioRateBytes"), pe.ioRateBytes},
            {QStringLiteral("ioRateText"), pe.ioRateBytes > 0 ? i18nc("data rate", "%1/s", fmtSize(pe.ioRateBytes)) : QStringLiteral("—")},
            {QStringLiteral("ownedByUser"), pe.ownedByUser},
            {QStringLiteral("state"), pe.state},
            {QStringLiteral("isProtected"), pe.isProtected},
        });
    }
    Q_EMIT processesChanged();
}

void TuneController::applyProcessTotals(const ProcessTotals &t)
{
    const double memPct = t.memTotalBytes > 0 ? 100.0 * double(t.memUsedBytes) / double(t.memTotalBytes) : 0.0;
    m_processTotals = {
        {QStringLiteral("cpuPercent"), t.cpuPercent},
        {QStringLiteral("cpuText"), i18nc("percentage", "%1%", fmtNum(t.cpuPercent))},
        {QStringLiteral("cpuCount"), t.cpuCount},
        {QStringLiteral("memUsedBytes"), t.memUsedBytes},
        {QStringLiteral("memTotalBytes"), t.memTotalBytes},
        {QStringLiteral("memPercent"), memPct},
        {QStringLiteral("memText"), i18nc("memory used of total", "%1 of %2", fmtSize(t.memUsedBytes), fmtSize(t.memTotalBytes))},
        {QStringLiteral("processCount"), t.processCount},
    };
}

void TuneController::setLiveProcesses(bool on)
{
    if (m_liveProcesses == on) {
        return;
    }
    m_liveProcesses = on;
    if (on) {
        refreshProcesses();
        m_procTimer.start();
    } else {
        m_procTimer.stop();
    }
    Q_EMIT liveProcessesChanged();
}

void TuneController::setLiveIntervalMs(int ms)
{
    ms = qBound(500, ms, 60000);
    if (m_liveIntervalMs == ms) {
        return;
    }
    m_liveIntervalMs = ms;
    m_procTimer.setInterval(ms);
    Q_EMIT liveProcessesChanged();
}

void TuneController::applyBrokenList(const QList<BrokenEntry> &broken)
{
    m_brokenList.clear();
    for (const BrokenEntry &be : broken) {
        m_brokenList.append(QVariantMap{
            {QStringLiteral("kind"), be.kind},
            {QStringLiteral("path"), be.path},
            {QStringLiteral("targetOrExec"), be.targetOrExec},
            {QStringLiteral("reason"), be.reason},
        });
    }
    m_integrityScanned = true;
    Q_EMIT integrityChanged();
}

void TuneController::loadBoostState()
{
    const bool hasScx = m_mockMode || !QStandardPaths::findExecutable(QStringLiteral("scxctl")).isEmpty();
    m_boostProfilesList.clear();
    for (const BoostProfileSpec &bp : BoostManager::availableProfiles(hasScx)) {
        m_boostProfilesList.append(QVariantMap{
            {QStringLiteral("id"), bp.id},
            {QStringLiteral("name"), bp.name},
            {QStringLiteral("subtitle"), bp.subtitle},
            {QStringLiteral("tradeoffWarning"), bp.tradeoffWarning},
            {QStringLiteral("targetPowerProfile"), bp.targetPowerProfile},
            {QStringLiteral("targetScxScheduler"), bp.targetScxScheduler},
            {QStringLiteral("targetScxMode"), bp.targetScxMode},
            {QStringLiteral("pauseBaloo"), bp.pauseBaloo},
            {QStringLiteral("commandPreview"), bp.commandPreview},
        });
    }
    const BoostRollbackState rb = BoostManager::loadRollbackState();
    m_boostRollbackMap = {
        {QStringLiteral("active"), rb.active},
        {QStringLiteral("activeProfileId"), rb.activeProfileId},
        {QStringLiteral("activeProfileName"), rb.activeProfileName},
        {QStringLiteral("appliedAtText"), QLocale().toString(QDateTime::fromString(rb.appliedAtIso, Qt::ISODate), QLocale::ShortFormat)},
        {QStringLiteral("previousPowerProfile"), rb.previousPowerProfile},
        {QStringLiteral("previousScxScheduler"), rb.previousScxScheduler},
    };
    Q_EMIT boostChanged();
}

qint64 TuneController::selectedCleanBytes() const
{
    qint64 sum = 0;
    for (const CleanTarget &t : m_targets) {
        if (m_selectedIds.contains(t.id)) {
            sum += t.bytes;
        }
    }
    return sum;
}

QString TuneController::selectedCleanText() const
{
    return fmtSize(selectedCleanBytes());
}

bool TuneController::selectedRequiresRoot() const
{
    for (const CleanTarget &t : m_targets) {
        if (m_selectedIds.contains(t.id) && t.requiresRoot) {
            return true;
        }
    }
    return false;
}

QString TuneController::totalReclaimableText() const
{
    return fmtSize(m_totalReclaimableBytes);
}

QVariantList TuneController::selectedIds() const
{
    QVariantList list;
    for (const QString &id : m_selectedIds) {
        list.append(id);
    }
    return list;
}

void TuneController::refreshAll()
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        applySystemSnapshot(MockData::systemSnapshot());
        applyCleanTargets(MockData::cleanTargets());
        applyProcessList(MockData::processes());
        applyBrokenList(MockData::brokenEntries());
        m_startupList = startupToVariant(MockData::startupItems());
        Q_EMIT startupChanged();
                return;
    }

    m_cancel.store(false);
    // Stage 0 (< 25ms): populate instant /proc + /sys telemetry immediately so the UI opens ready
    applySystemSnapshot(SysProbe::collectFast());

    m_pendingJobs = 3;
    setBusy(true, i18nc("status", "Checking the system…"), true);

    auto finishOne = [this]() {
        if (--m_pendingJobs <= 0) {
            m_pendingJobs = 0;
            finishScan();
        }
    };

    auto *wSys = new QFutureWatcher<SystemSnapshot>(this);
    QObject::connect(wSys, &QFutureWatcher<SystemSnapshot>::finished, this, [wSys, finishOne, this]() {
        applySystemSnapshot(wSys->result());
        wSys->deleteLater();
        finishOne();
    });
    wSys->setFuture(QtConcurrent::run(&m_pool, []() { return SysProbe::collect(); }));

    auto *wClean = new QFutureWatcher<QList<CleanTarget>>(this);
    QObject::connect(wClean, &QFutureWatcher<QList<CleanTarget>>::finished, this, [wClean, finishOne, this]() {
        applyCleanTargets(wClean->result());
        wClean->deleteLater();
        finishOne();
    });
    wClean->setFuture(QtConcurrent::run(&m_pool, [this]() { return CleanEngine::scanAll(&m_cancel); }));

    auto *wProc = new QFutureWatcher<QList<ProcessEntry>>(this);
    QObject::connect(wProc, &QFutureWatcher<QList<ProcessEntry>>::finished, this, [wProc, finishOne, this]() {
        applyProcessList(wProc->result());
        wProc->deleteLater();
        finishOne();
    });
    wProc->setFuture(QtConcurrent::run(&m_pool, []() { return ProcessMonitor::topProcesses(1000, QStringLiteral("rss")); }));
}

void TuneController::refreshSystemOnly()
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        applySystemSnapshot(MockData::systemSnapshot());
        return;
    }
    setBusy(true, i18nc("status", "Updating system information…"));
    auto *watcher = new QFutureWatcher<SystemSnapshot>(this);
    QObject::connect(watcher, &QFutureWatcher<SystemSnapshot>::finished, this, [watcher, this]() {
        applySystemSnapshot(watcher->result());
        watcher->deleteLater();
        setBusy(false);
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, []() { return SysProbe::collect(); }));
}

void TuneController::refreshNetwork()
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        applyNetworkSnapshot(MockData::networkSnapshot());
        return;
    }
    setBusy(true, i18nc("status", "Analyzing Wi-Fi signal, DNS & open ports…"));
    auto *watcher = new QFutureWatcher<NetworkSnapshot>(this);
    QObject::connect(watcher, &QFutureWatcher<NetworkSnapshot>::finished, this, [watcher, this]() {
        applyNetworkSnapshot(watcher->result());
        watcher->deleteLater();
        setBusy(false);
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, []() { return NetProbe::collect(); }));
}

void TuneController::runConnectivityTest()
{
    if (m_busy) {
        return;
    }
    setBusy(true, i18nc("status", "Testing DNS, IPv4 & IPv6 connectivity…"));
    auto *watcher = new QFutureWatcher<ConnectivityProbeResult>(this);
    QObject::connect(watcher, &QFutureWatcher<ConnectivityProbeResult>::finished, this, [watcher, this]() {
        const ConnectivityProbeResult r = watcher->result();
        watcher->deleteLater();
        m_connectivityMap = {
            {QStringLiteral("tested"), true},
            {QStringLiteral("dnsOk"), r.dnsOk},
            {QStringLiteral("dnsMs"), r.dnsLatencyMs},
            {QStringLiteral("ipv4Ok"), r.ipv4Ok},
            {QStringLiteral("ipv4Ms"), r.ipv4LatencyMs},
            {QStringLiteral("ipv6Ok"), r.ipv6Ok},
            {QStringLiteral("ipv6Ms"), r.ipv6LatencyMs},
            {QStringLiteral("diagnosis"), r.diagnosis},
        };
        Q_EMIT connectivityChanged();
        setBusy(false);
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, []() { return NetProbe::runLiveConnectivityTest(); }));
}

void TuneController::resetWifiProfileDns(const QString &profileName)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the DNS of %1 would be automatic.", profileName));
        return;
    }
    const ActionOutcome r = OsHistoryManager::applyWifiDnsResetReversible(profileName);
    showOutcome(r);
    loadOsHistory();
    refreshNetwork();
}

void TuneController::refreshProcesses(const QString &sortBy)
{
    // Sorting happens in the page; sortBy is kept for older callers.
    Q_UNUSED(sortBy)
    if (m_mockMode) {
        QList<ProcessEntry> procs = MockData::processes();
        if (!m_processesList.isEmpty()) {
            // Live updates in the sample data: move the numbers a little.
            for (ProcessEntry &pe : procs) {
                pe.cpuPercent = qMax(0.0, pe.cpuPercent + (QRandomGenerator::global()->bounded(200) - 100) / 50.0);
                pe.ioRateBytes = QRandomGenerator::global()->bounded(2 * 1024 * 1024);
            }
        }
        ProcessTotals t;
        t.cpuCount = 8;
        t.processCount = procs.size();
        t.memTotalBytes = 16LL * 1024 * 1024 * 1024;
        for (const ProcessEntry &pe : std::as_const(procs)) {
            t.cpuPercent += pe.cpuPercent / t.cpuCount;
            t.memUsedBytes += pe.rssBytes;
        }
        applyProcessTotals(t);
        applyProcessList(procs);
        return;
    }
    if (m_procInFlight) {
        return; // the previous sample is still being read
    }
    m_procInFlight = true;
    struct Sample {
        QList<ProcessEntry> procs;
        ProcessTotals totals;
    };
    auto *watcher = new QFutureWatcher<Sample>(this);
    QObject::connect(watcher, &QFutureWatcher<Sample>::finished, this, [watcher, this]() {
        const Sample smp = watcher->result();
        watcher->deleteLater();
        m_procInFlight = false;
        applyProcessTotals(smp.totals);
        applyProcessList(smp.procs);
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [sampler = m_sampler]() {
        Sample smp;
        smp.procs = sampler->sample(&smp.totals);
        return smp;
    }));
}

bool TuneController::terminateProcess(int pid, bool forceKill)
{
    if (m_busy) {
        return false;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the process %1 would be ended.", QString::number(pid)));
        return true;
    }
    setBusy(true, i18nc("status", "Ending the process…"));
    auto *watcher = new QFutureWatcher<QPair<bool, QString>>(this);
    QObject::connect(watcher, &QFutureWatcher<QPair<bool, QString>>::finished, this, [watcher, pid, this]() {
        const auto [ok, err] = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        if (ok) {
            showBanner(i18nc("proc", "Asked the process to close (PID %1).", QString::number(pid)));
            refreshProcesses();
        } else {
            showBanner(err, QStringLiteral("error"));
        }
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [pid, forceKill]() {
        QString err;
        const bool ok = ProcessMonitor::terminateProcess(pid, forceKill, &err);
        return qMakePair(ok, err);
    }));
    return true;
}

void TuneController::scanIntegrity()
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        applyBrokenList(MockData::brokenEntries());
        return;
    }
    m_cancel.store(false);
    setBusy(true, i18nc("status", "Looking for broken shortcuts and links…"), true);
    auto *watcher = new QFutureWatcher<QList<BrokenEntry>>(this);
    QObject::connect(watcher, &QFutureWatcher<QList<BrokenEntry>>::finished, this, [watcher, this]() {
        applyBrokenList(watcher->result());
        watcher->deleteLater();
        finishScan();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [this]() { return IntegrityChecker::scanUserIntegrity(&m_cancel); }));
}

void TuneController::checkPackagesIntegrity()
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        m_pkgIssuesList.clear();
        m_packagesChecked = true;
        Q_EMIT integrityChanged();
        return;
    }
    m_cancel.store(false);
    setBusy(true, i18nc("status", "Checking the files of installed packages…"), true);
    auto *watcher = new QFutureWatcher<QList<PackageIntegrityIssue>>(this);
    QObject::connect(watcher, &QFutureWatcher<QList<PackageIntegrityIssue>>::finished, this, [watcher, this]() {
        m_pkgIssuesList.clear();
        const auto list = watcher->result();
        for (const auto &pi : list) {
            m_pkgIssuesList.append(QVariantMap{
                {QStringLiteral("packageName"), pi.packageName},
                {QStringLiteral("details"), pi.details},
            });
        }
        watcher->deleteLater();
        m_packagesChecked = !m_cancel.load();
        Q_EMIT integrityChanged();
        if (m_packagesChecked) {
            showBanner(list.isEmpty() ? i18nc("pkg", "All package files are in place.")
                                      : i18ncp("pkg", "%1 package has missing files.", "%1 packages have missing files.", list.size()),
                       list.isEmpty() ? QStringLiteral("positive") : QStringLiteral("warning"));
        }
        finishScan();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [this]() { return IntegrityChecker::checkPackagesPacmanQk(&m_cancel); }));
}

bool TuneController::removeBrokenEntry(const QString &kind, const QString &path)
{
    if (m_busy) {
        return false;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "%1 would be removed.", path));
        return true;
    }
    bool ok = false;
    if (kind == QLatin1String("symlink")) {
        // Remoção permanente: só de um link simbólico de verdade e nunca de um caminho protegido.
        // (Defesa caso este método seja acionado com um alvo inesperado.)
        if (!QFileInfo(path).isSymLink()) {
            showBanner(i18nc("integrity", "Not removed: %1 is not a broken link.", QFileInfo(path).fileName()), QStringLiteral("warning"));
            return false;
        }
        if (PathGuard().classify(path).risk == PathRisk::Protected) {
            showBanner(i18nc("integrity", "%1 was not removed because it is protected.", QFileInfo(path).fileName()), QStringLiteral("warning"));
            return false;
        }
        ok = QFile::remove(path);
    } else {
        QString out;
        ok = QFile::moveToTrash(path, &out);
    }
    if (ok) {
        showBanner(kind == QLatin1String("symlink") ? i18nc("integrity", "Link removed: %1", QFileInfo(path).fileName())
                                                  : i18nc("integrity", "Shortcut moved to the Trash: %1", QFileInfo(path).fileName()));
        scanIntegrity();
    } else {
        showBanner(i18nc("integrity", "Could not remove %1. Check whether you have permission to change this folder.", path), QStringLiteral("error"));
    }
    return ok;
}

void TuneController::applyBoostProfile(const QString &profileId)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the profile would be applied."));
        return;
    }
    setBusy(true, i18nc("status", "Applying the profile…"));
    auto *watcher = new QFutureWatcher<ActionOutcome>(this);
    QObject::connect(watcher, &QFutureWatcher<ActionOutcome>::finished, this, [watcher, profileId, this]() {
        const ActionOutcome r = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        if (r.ok) {
            Autopilot::appendHistory(QStringLiteral("Boost: ") + profileId, 0, r.message);
            loadAutopilotState();
        }
        showOutcome(r);
        loadBoostState();
        refreshSystemOnly();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [profileId, sys = m_lastSys]() {
        QString log;
        return BoostManager::applyBoostProfile(profileId, sys, &log);
    }));
}

void TuneController::rollbackBoost()
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the previous settings would be restored."));
        return;
    }
    setBusy(true, i18nc("status", "Restoring the previous settings…"));
    auto *watcher = new QFutureWatcher<ActionOutcome>(this);
    QObject::connect(watcher, &QFutureWatcher<ActionOutcome>::finished, this, [watcher, this]() {
        const ActionOutcome r = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        if (r.ok) {
            Autopilot::appendHistory(QStringLiteral("Boost Rollback"), 0, r.message);
            loadAutopilotState();
        }
        showOutcome(r);
        loadBoostState();
        refreshSystemOnly();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, []() {
        QString log;
        return BoostManager::rollbackBoost(&log);
    }));
}

void TuneController::scanCleanTargets()
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        applyCleanTargets(MockData::cleanTargets());
        return;
    }
    m_cancel.store(false);
    setBusy(true, i18nc("status", "Looking for files to clean…"), true);
    auto *watcher = new QFutureWatcher<QList<CleanTarget>>(this);
    QObject::connect(watcher, &QFutureWatcher<QList<CleanTarget>>::finished, this, [watcher, this]() {
        applyCleanTargets(watcher->result());
        watcher->deleteLater();
        finishScan();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [this]() { return CleanEngine::scanAll(&m_cancel); }));
}

void TuneController::scanAnalyzer(const QString &customRoot)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        // Sample data only: the simulation never looks at the real home folder.
        const PathGuard guard(MockData::home(), false);
        m_topConsumers = consumersToVariant(MockData::topConsumers(), guard);
        m_oldDownloads = consumersToVariant(MockData::oldDownloads(), guard);
        m_devArtifacts = consumersToVariant(MockData::devArtifacts(), guard);
        m_analyzerScanned = true;
        Q_EMIT analyzerChanged();
        return;
    }
    m_cancel.store(false);
    const QString root = customRoot.isEmpty() ? QDir::homePath() : customRoot;
    setBusy(true, i18nc("status", "Looking for large files, old builds and old downloads…"), true);

    auto *watcher = new QFutureWatcher<void>(this);
    QObject::connect(watcher, &QFutureWatcher<void>::finished, this, [watcher, this]() {
        watcher->deleteLater();
        finishScan();
    });
    // A custom root is honoured for every scan; with the default (Home) root,
    // stale builds are searched in the usual projects folder when it exists.
    QString projPath = root;
    if (customRoot.isEmpty()) {
        for (const QString &name : {QStringLiteral("Projetos"), QStringLiteral("Projects"), QStringLiteral("projects")}) {
            const QString candidate = QDir::homePath() + QLatin1Char('/') + name;
            if (QFileInfo(candidate).isDir()) {
                projPath = candidate;
                break;
            }
        }
    }
    watcher->setFuture(QtConcurrent::run(&m_pool, [this, root, projPath]() {
        const auto top = DiskScanner::scanTopConsumers(root, 30, 25LL * 1024 * 1024, &m_cancel);
        const QString dlPath = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        const auto oldDl = DiskScanner::scanOldDownloads(dlPath, 60, 1024 * 1024, &m_cancel);
        const auto devs = DiskScanner::scanInactiveDevArtifacts(projPath, 14, 10LL * 1024 * 1024, &m_cancel);

        // What is shown with a trash button is checked once here, and again
        // right before it is moved.
        const PathGuard guard;
        const QVariantList vTop = consumersToVariant(top, guard);
        const QVariantList vDl = consumersToVariant(oldDl, guard);
        const QVariantList vDevs = consumersToVariant(devs, guard);

        QMetaObject::invokeMethod(this, [this, vTop, vDl, vDevs]() {
            m_topConsumers = vTop;
            m_oldDownloads = vDl;
            m_devArtifacts = vDevs;
            m_analyzerScanned = true;
            Q_EMIT analyzerChanged();
        }, Qt::QueuedConnection);
    }));
}

void TuneController::scanDuplicates(const QString &customRoot, qint64 minBytes, bool includeHidden)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        m_duplicateGroups = duplicatesToVariant(MockData::duplicateGroups(), PathGuard(MockData::home(), false));
        m_duplicatesScanned = true;
        Q_EMIT duplicatesChanged();
        return;
    }
    m_cancel.store(false);
    const QString root = customRoot.isEmpty() ? QDir::homePath() : customRoot;
    setBusy(true, i18nc("status", "Comparing files to find duplicates…"), true);

    auto *watcher = new QFutureWatcher<QVariantList>(this);
    QObject::connect(watcher, &QFutureWatcher<QVariantList>::finished, this, [watcher, this]() {
        m_duplicateGroups = watcher->result();
        watcher->deleteLater();
        m_duplicatesScanned = true;
        Q_EMIT duplicatesChanged();
        finishScan();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [this, root, minBytes, includeHidden]() {
        DuplicateScanOptions opt;
        opt.minFileBytes = qMax<qint64>(4096, minBytes);
        opt.maxGroups = 200;
        opt.includeHidden = includeHidden;
        const QList<DuplicateGroup> groups = DiskScanner::scanDuplicates(root, opt, &m_cancel);
        return duplicatesToVariant(groups, PathGuard());
    }));
}

void TuneController::pruneDuplicateGroups(const QSet<QString> &gone)
{
    if (gone.isEmpty()) {
        return;
    }
    QVariantList kept;
    for (const QVariant &gv : std::as_const(m_duplicateGroups)) {
        QVariantMap g = gv.toMap();
        QVariantList files;
        QStringList paths;
        for (const QVariant &fv : g.value(QStringLiteral("files")).toList()) {
            const QString path = fv.toMap().value(QStringLiteral("path")).toString();
            if (!gone.contains(path)) {
                files << fv;
                paths << path;
            }
        }
        if (files.size() < 2) {
            continue;
        }
        const qint64 size = g.value(QStringLiteral("fileSize")).toLongLong();
        g[QStringLiteral("files")] = files;
        g[QStringLiteral("paths")] = paths;
        g[QStringLiteral("reclaimBytes")] = size * (files.size() - 1);
        g[QStringLiteral("reclaimText")] = fmtSize(size * (files.size() - 1));
        if (!paths.contains(g.value(QStringLiteral("keeperPath")).toString())) {
            g[QStringLiteral("keeperPath")] = paths.first();
        }
        kept << g;
    }
    m_duplicateGroups = kept;
    Q_EMIT duplicatesChanged();
}

void TuneController::trashDuplicates(const QVariantList &items, bool dryRun)
{
    if (m_busy || items.isEmpty()) {
        return;
    }
    QList<QPair<QString, QString>> pairs; // copy, keeper
    for (const QVariant &v : items) {
        const QVariantMap m = v.toMap();
        pairs.append({m.value(QStringLiteral("path")).toString(), m.value(QStringLiteral("keeper")).toString()});
    }
    if (m_mockMode) {
        CleanResult res;
        res.dryRun = true;
        res.ok = true;
        res.movedToTrash = pairs.size();
        for (const auto &pr : std::as_const(pairs)) {
            res.log += i18nc("mock", "%1 would go to the Trash.", pr.first) + QLatin1Char('\n');
        }
        Q_EMIT cleanFinished(true, cleanSummary(res), res.log, true);
        return;
    }
    m_cancel.store(false);
    setBusy(true, dryRun ? i18nc("status", "Checking the copies…") : i18nc("status", "Checking the copies and moving them to the Trash…"), true);
    struct Outcome {
        CleanResult res;
        QSet<QString> gone;
    };
    auto *watcher = new QFutureWatcher<Outcome>(this);
    QObject::connect(watcher, &QFutureWatcher<Outcome>::finished, this, [watcher, this, dryRun]() {
        const Outcome o = watcher->result();
        watcher->deleteLater();
        finishScan();
        Q_EMIT cleanFinished(o.res.ok, cleanSummary(o.res), cleanLog(o.res), dryRun);
        if (!dryRun) {
            pruneDuplicateGroups(o.gone);
        }
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [this, pairs, dryRun]() {
        Outcome o;
        CleanResult &res = o.res;
        res.dryRun = dryRun;
        const PathGuard guard;
        QHash<QString, QByteArray> keeperHashes;
        const auto log = [&res](const QString &line) {
            res.log += line + QLatin1Char('\n');
        };
        if (dryRun) {
            log(i18nc("clean log", "Simulation: nothing below was changed."));
        }
        for (const auto &[copy, keeper] : pairs) {
            if (m_cancel.load()) {
                break;
            }
            const QFileInfo cfi(copy);
            const QFileInfo kfi(keeper);
            // The copy that stays must still be there and still be the same file.
            if (copy.isEmpty() || copy == keeper || !kfi.isFile() || !cfi.isFile() || cfi.size() != kfi.size()
                || cfi.canonicalFilePath() == kfi.canonicalFilePath()) {
                ++res.skipped;
                log(i18nc("clean log", "Skipped %1: the copy that stays is missing or no longer the same.", copy));
                continue;
            }
            const PathVerdict v = guard.classify(copy);
            if (v.risk == PathRisk::Protected) {
                ++res.skipped;
                log(i18nc("clean log", "Skipped %1: %2", copy, v.reason));
                continue;
            }
            if (!keeperHashes.contains(keeper)) {
                keeperHashes.insert(keeper, DiskScanner::fileContentHash(keeper, &m_cancel));
            }
            const QByteArray kh = keeperHashes.value(keeper);
            if (kh.isEmpty() || DiskScanner::fileContentHash(copy, &m_cancel) != kh) {
                ++res.skipped;
                log(i18nc("clean log", "Skipped %1: its content changed since the scan.", copy));
                continue;
            }
            if (dryRun) {
                ++res.movedToTrash;
                res.trashedBytes += cfi.size();
                log(i18nc("clean log", "Would move to the Trash: %1 (%2)", copy, fmtSize(cfi.size())));
                continue;
            }
            if (QFile::moveToTrash(copy)) {
                ++res.movedToTrash;
                res.trashedBytes += cfi.size();
                o.gone.insert(copy);
                log(i18nc("clean log", "Moved to Trash: %1", copy));
            } else {
                res.errors << i18nc("clean error", "Failed to move to Trash: %1", copy);
            }
        }
        res.ok = res.errors.isEmpty();
        return o;
    }));
}

QVariantMap TuneController::pathRisk(const QString &path) const
{
    const PathVerdict v = PathGuard().classify(path);
    return {{QStringLiteral("risk"), int(v.risk)}, {QStringLiteral("reason"), v.reason}};
}

void TuneController::refreshStartup()
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        m_startupList = startupToVariant(MockData::startupItems());
        Q_EMIT startupChanged();
        return;
    }
    setBusy(true, i18nc("status", "Listing apps and services…"));
    auto *watcher = new QFutureWatcher<QList<StartupItem>>(this);
    QObject::connect(watcher, &QFutureWatcher<QList<StartupItem>>::finished, this, [watcher, this]() {
        m_startupList = startupToVariant(watcher->result());
        watcher->deleteLater();
        Q_EMIT startupChanged();
        setBusy(false);
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [blame = m_lastSys.bootBlameTop]() { return ServiceManager::listAll(blame); }));
}

void TuneController::setTargetSelected(const QString &id, bool selected)
{
    setTargetsSelected({id}, selected);
}

void TuneController::setTargetsSelected(const QStringList &ids, bool selected)
{
    for (const QString &id : ids) {
        if (selected) {
            m_selectedIds.insert(id);
        } else {
            m_selectedIds.remove(id);
        }
    }
    Q_EMIT selectionChanged();
}

void TuneController::selectUpTo(SafetyLevel level)
{
    m_selectedIds.clear();
    for (const CleanTarget &t : std::as_const(m_targets)) {
        if (t.safety <= level) {
            m_selectedIds.insert(t.id);
        }
    }
    Q_EMIT selectionChanged();
}

void TuneController::selectSafePreset()
{
    selectUpTo(SafetyLevel::Safe);
}

void TuneController::selectDevPreset()
{
    selectUpTo(SafetyLevel::Moderate);
}

void TuneController::clearSelection()
{
    m_selectedIds.clear();
    Q_EMIT selectionChanged();
}

void TuneController::executeClean(bool createBtrfsSnapshot, bool dryRun)
{
    if (m_busy) {
        return;
    }
    const QStringList ids = m_selectedIds.values();
    if (ids.isEmpty()) {
        return;
    }
    if (m_mockMode) {
        const QString msg = i18nc("mock", "Simulation: %1 would be freed. Nothing was deleted.", selectedCleanText());
        Q_EMIT cleanFinished(true, msg, ids.join(QLatin1Char('\n')), true);
        return;
    }
    setBusy(true, dryRun ? i18nc("status", "Simulating the cleanup…") : i18nc("status", "Cleaning…"));
    auto *watcher = new QFutureWatcher<CleanResult>(this);
    QObject::connect(watcher, &QFutureWatcher<CleanResult>::finished, this, [watcher, this, dryRun]() {
        const CleanResult res = watcher->result();
        watcher->deleteLater();
        setBusy(false);

        const QString summary = cleanSummary(res);
        if (dryRun) {
            // Nothing changed: keep the selection so the real cleanup is one click away.
            Q_EMIT cleanFinished(res.ok, summary, cleanLog(res), true);
            return;
        }

        if (res.removedTargets > 0) {
            Autopilot::appendHistory(QStringLiteral("Manual Clean"), res.freedBytes, summary);
            loadAutopilotState();
        }
        if (res.aborted) {
            // Password dialog dismissed: keep the selection for another try.
            showBanner(summary, QStringLiteral("warning"));
            return;
        }
        Q_EMIT cleanFinished(res.ok, summary, cleanLog(res), false);
        clearSelection();
        scanCleanTargets();
    });

    watcher->setFuture(QtConcurrent::run(&m_pool, [targets = m_targets, ids, createBtrfsSnapshot, dryRun]() {
        return CleanEngine::execute(targets, ids, createBtrfsSnapshot, dryRun);
    }));
}

bool TuneController::moveFileToTrash(const QString &path)
{
    if (m_mockMode) {
        showSimulated(i18nc("mock", "%1 would go to the Trash.", path));
        return true;
    }
    if (!QFileInfo::exists(path)) {
        showBanner(i18nc("trash", "This item no longer exists: %1", path), QStringLiteral("warning"));
        return true; // the list is out of date, let the caller scan again
    }
    const PathVerdict v = PathGuard().classify(path);
    if (v.risk == PathRisk::Protected) {
        showBanner(i18nc("trash", "%1 was not moved. %2", QFileInfo(path).fileName(), v.reason), QStringLiteral("warning"));
        return false;
    }
    QString outPath;
    if (QFile::moveToTrash(path, &outPath)) {
        showBanner(i18nc("trash", "Moved to the Trash: %1", QFileInfo(path).fileName()));
        return true;
    }
    showBanner(i18nc("trash", "Could not move to the Trash: %1", path), QStringLiteral("error"));
    return false;
}

void TuneController::revealInFileManager(const QString &path)
{
    const QFileInfo fi(path);
    const QString dirPath = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
    QDesktopServices::openUrl(QUrl::fromLocalFile(dirPath));
}

void TuneController::openHardwareInfo()
{
    // Full hardware inventory is KInfoCenter's job; KTune only shows what
    // matters for storage and performance.
    const QString exe = QStandardPaths::findExecutable(QStringLiteral("kinfocenter"));
    if (exe.isEmpty() || !QProcess::startDetached(exe, {})) {
        showBanner(i18nc("banner", "KInfoCenter is not installed. Install the kinfocenter package to see the hardware details."), QStringLiteral("warning"));
    }
}

void TuneController::switchScxScheduler(const QString &scheduler, const QString &mode)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the CPU scheduler would change."));
        return;
    }
    setBusy(true, i18nc("status", "Changing the CPU scheduler…"));
    auto *watcher = new QFutureWatcher<ActionOutcome>(this);
    QObject::connect(watcher, &QFutureWatcher<ActionOutcome>::finished, this, [watcher, this]() {
        const ActionOutcome r = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        showOutcome(r, i18nc("banner", "CPU scheduler changed."));
        loadOsHistory();
        refreshSystemOnly();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [scheduler, mode, prevS = m_lastSys.scxScheduler, prevM = m_lastSys.scxMode]() {
        return OsHistoryManager::applyScxReversible(scheduler, mode, prevS, prevM);
    }));
}

void TuneController::setPowerProfile(const QString &profile)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        m_systemMap[QStringLiteral("powerProfile")] = profile;
        Q_EMIT systemChanged();
        showSimulated(i18nc("mock", "the power profile would change."));
        return;
    }
    const ActionOutcome r = OsHistoryManager::applyPowerProfileReversible(profile, m_lastSys.powerProfile);
    showOutcome(r, i18nc("power", "Power profile: %1.", Optimizer::powerProfileLabel(profile)));
    loadOsHistory();
    refreshSystemOnly();
}

void TuneController::setEarlyOomEnabled(bool enable, bool protectWayland)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the freeze protection would change."));
        return;
    }
    setBusy(true, i18nc("status", "Changing the freeze protection…"));
    auto *watcher = new QFutureWatcher<ActionOutcome>(this);
    QObject::connect(watcher, &QFutureWatcher<ActionOutcome>::finished, this, [watcher, enable, this]() {
        const ActionOutcome r = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        showOutcome(r, enable ? i18nc("banner", "Freeze protection is on.") : i18nc("banner", "Freeze protection is off."));
        loadOsHistory();
        refreshSystemOnly();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [enable, protectWayland, prevEn = m_lastSys.earlyoomEnabled, prevAct = m_lastSys.earlyoomActive]() {
        return OsHistoryManager::applyEarlyOomReversible(enable, protectWayland, prevEn, prevAct);
    }));
}

void TuneController::setWaitOnlineEnabled(bool enable)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the wait for the network would change."));
        return;
    }
    setBusy(true, i18nc("status", "Changing the wait for the network…"));
    auto *watcher = new QFutureWatcher<ActionOutcome>(this);
    QObject::connect(watcher, &QFutureWatcher<ActionOutcome>::finished, this, [watcher, enable, this]() {
        const ActionOutcome r = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        showOutcome(r, enable ? i18nc("banner", "The boot will wait for the network.") : i18nc("banner", "The boot will no longer wait for the network."));
        loadOsHistory();
        refreshSystemOnly();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [enable, prev = m_lastSys.waitOnlineEnabled]() {
        return OsHistoryManager::applyWaitOnlineReversible(enable, prev);
    }));
}

void TuneController::setWifiPowerSaveDisabled(bool disablePowersave)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the Wi-Fi power saving would change."));
        return;
    }
    setBusy(true, i18nc("status", "Changing the Wi-Fi power saving…"));
    auto *watcher = new QFutureWatcher<ActionOutcome>(this);
    QObject::connect(watcher, &QFutureWatcher<ActionOutcome>::finished, this, [watcher, disablePowersave, this]() {
        const ActionOutcome r = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        showOutcome(r, disablePowersave ? i18nc("banner", "Wi-Fi power saving is off.") : i18nc("banner", "Wi-Fi power saving is back to the default."));
        loadOsHistory();
        refreshSystemOnly();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [disablePowersave, prev = m_lastSys.wifiPowersaveConfOff]() {
        return OsHistoryManager::applyWifiPowerSaveReversible(disablePowersave, prev);
    }));
}

void TuneController::configureVaapi(bool enable, bool disableAv1InFirefox)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the browser settings would change."));
        return;
    }
    const ActionOutcome r = OsHistoryManager::applyVaapiReversible(enable, disableAv1InFirefox);
    showOutcome(r);
    loadOsHistory();
    refreshSystemOnly();
}

void TuneController::configureBalooExclusions()
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the file search settings would change."));
        return;
    }
    const ActionOutcome r = OsHistoryManager::applyBalooReversible();
    showOutcome(r);
    loadOsHistory();
    refreshSystemOnly();
}

void TuneController::createSafetySnapshot(const QString &desc)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "a snapshot would be created."));
        return;
    }
    setBusy(true, i18nc("status", "Creating the snapshot…"));
    auto *watcher = new QFutureWatcher<ActionOutcome>(this);
    QObject::connect(watcher, &QFutureWatcher<ActionOutcome>::finished, this, [watcher, this]() {
        const ActionOutcome r = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        showOutcome(r, i18nc("snapper", "Snapshot created."));
        refreshSystemOnly();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [desc]() { return Optimizer::createSafetySnapshot(desc); }));
}

void TuneController::runHealthAction(const QString &actionId)
{
    if (actionId == QLatin1String("toggle_earlyoom")) {
        setEarlyOomEnabled(!m_lastSys.earlyoomActive || !m_lastSys.earlyoomProtectsWayland, true);
    } else if (actionId == QLatin1String("toggle_wait_online")) {
        setWaitOnlineEnabled(!m_lastSys.waitOnlineEnabled);
    } else if (actionId == QLatin1String("disable_wifi_ps")) {
        setWifiPowerSaveDisabled(true);
    } else if (actionId == QLatin1String("enable_vaapi")) {
        configureVaapi(true, true);
    } else if (actionId == QLatin1String("tune_baloo")) {
        configureBalooExclusions();
    } else if (actionId == QLatin1String("enable_fstrim")) {
        // Reuses the reversible service toggle, so it lands in the OS history.
        setStartupEnabled(QStringLiteral("system-unit:fstrim.timer"), QStringLiteral("system-unit"), QStringLiteral("fstrim.timer"), true, true);
    } else if (actionId.startsWith(QLatin1String("open_"))) {
        // Section ids understood by Main.qml ("section" or "section/subpage").
        static const QHash<QString, QString> targets = {
            {QStringLiteral("open_storage"), QStringLiteral("storage")},
            {QStringLiteral("open_processes"), QStringLiteral("performance/processes")},
            {QStringLiteral("open_performance"), QStringLiteral("performance")},
            {QStringLiteral("open_optimizer"), QStringLiteral("performance")},
            {QStringLiteral("open_startup"), QStringLiteral("startup")},
            {QStringLiteral("open_diagnostics"), QStringLiteral("diagnostics")},
            {QStringLiteral("open_hardware"), QStringLiteral("diagnostics")},
        };
        Q_EMIT navigateRequested(targets.value(actionId, QStringLiteral("overview")));
    }
}

void TuneController::setStartupEnabled(const QString &id, const QString &sourceKind, const QString &filePath, bool enabled, bool applyNow)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "%1 would be turned on or off.", filePath));
        return;
    }
    bool prevEnabled = !enabled;
    bool prevActive = !enabled;
    for (const QVariant &v : m_startupList) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            prevEnabled = m.value(QStringLiteral("enabled")).toBool();
            prevActive = m.value(QStringLiteral("active")).toBool();
            break;
        }
    }
    if (sourceKind == QLatin1String("system-unit")) {
        setBusy(true, i18nc("status", "Changing %1…", filePath));
        auto *watcher = new QFutureWatcher<ActionOutcome>(this);
        QObject::connect(watcher, &QFutureWatcher<ActionOutcome>::finished, this, [watcher, this]() {
            const ActionOutcome r = watcher->result();
            watcher->deleteLater();
            setBusy(false);
            showOutcome(r);
            loadOsHistory();
            refreshStartup();
            refreshSystemOnly();
        });
        watcher->setFuture(QtConcurrent::run(&m_pool, [sourceKind, filePath, enabled, prevEnabled, prevActive, applyNow]() {
            return OsHistoryManager::applyStartupToggleReversible(sourceKind, filePath, enabled, prevEnabled, prevActive, applyNow);
        }));
        return;
    }
    const ActionOutcome r = OsHistoryManager::applyStartupToggleReversible(sourceKind, filePath, enabled, prevEnabled, prevActive, applyNow);
    showOutcome(r);
    loadOsHistory();
    refreshStartup();
}

void TuneController::loadOsHistory()
{
    m_osHistoryList.clear();
    m_osActiveChangeCount = 0;
    if (m_mockMode) {
        m_osHistoryList.append(QVariantMap{
            {QStringLiteral("id"), QStringLiteral("mock_1")},
            {QStringLiteral("timestampText"), QLocale().toString(QDateTime::currentDateTime(), QLocale::ShortFormat)},
            {QStringLiteral("title"), QStringLiteral("CPU scheduler: kernel default → scx_bpfland")},
            {QStringLiteral("summary"), QStringLiteral("Simulated entry")},
            {QStringLiteral("reverted"), false},
        });
        m_osHistoryList.append(QVariantMap{
            {QStringLiteral("id"), QStringLiteral("mock_2")},
            {QStringLiteral("timestampText"), QLocale().toString(QDateTime::currentDateTime().addDays(-2), QLocale::ShortFormat)},
            {QStringLiteral("title"), QStringLiteral("Service turned off: cups.service")},
            {QStringLiteral("summary"), QStringLiteral("Simulated entry")},
            {QStringLiteral("reverted"), true},
        });
        m_osActiveChangeCount = 1;
        Q_EMIT osHistoryChanged();
        return;
    }
    const auto entries = OsHistoryManager::loadEntries();
    for (int i = entries.size() - 1; i >= 0; --i) {
        const OsChangeEntry &e = entries.at(i);
        if (!e.reverted) {
            ++m_osActiveChangeCount;
        }
        m_osHistoryList.append(QVariantMap{
            {QStringLiteral("id"), e.id},
            {QStringLiteral("timestampText"), QLocale().toString(QDateTime::fromString(e.timestampIso, Qt::ISODate), QLocale::ShortFormat)},
            {QStringLiteral("title"), QString(e.title).replace(QStringLiteral(" -> "), QStringLiteral(" → "))},
            {QStringLiteral("summary"), OsHistoryManager::displaySummary(e)},
            {QStringLiteral("reverted"), e.reverted},
        });
    }
    Q_EMIT osHistoryChanged();
}

void TuneController::revertOsChange(const QString &id)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        for (int i = 0; i < m_osHistoryList.size(); ++i) {
            QVariantMap m = m_osHistoryList.at(i).toMap();
            if (m.value(QStringLiteral("id")).toString() == id) {
                m[QStringLiteral("reverted")] = true;
                m_osHistoryList[i] = m;
            }
        }
        m_osActiveChangeCount = 0;
        Q_EMIT osHistoryChanged();
        showSimulated(i18nc("mock", "the change would be undone."));
        return;
    }
    setBusy(true, i18nc("status", "Undoing the change…"));
    auto *watcher = new QFutureWatcher<ActionOutcome>(this);
    QObject::connect(watcher, &QFutureWatcher<ActionOutcome>::finished, this, [watcher, this]() {
        const ActionOutcome r = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        showOutcome(r, i18nc("banner", "Change undone."));
        loadOsHistory();
        refreshSystemOnly();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [id]() { return OsHistoryManager::revertById(id); }));
}

void TuneController::revertAllOsChanges()
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        for (int i = 0; i < m_osHistoryList.size(); ++i) {
            QVariantMap m = m_osHistoryList.at(i).toMap();
            m[QStringLiteral("reverted")] = true;
            m_osHistoryList[i] = m;
        }
        m_osActiveChangeCount = 0;
        Q_EMIT osHistoryChanged();
        showSimulated(i18nc("mock", "all changes would be undone."));
        return;
    }
    setBusy(true, i18nc("status", "Undoing all changes…"));
    auto *watcher = new QFutureWatcher<ActionOutcome>(this);
    QObject::connect(watcher, &QFutureWatcher<ActionOutcome>::finished, this, [watcher, this]() {
        const ActionOutcome r = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        showOutcome(r);
        loadOsHistory();
        refreshSystemOnly();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, []() { return OsHistoryManager::revertAllActive(); }));
}

void TuneController::setSwappiness(int value)
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        m_systemMap[QStringLiteral("swappiness")] = value;
        Q_EMIT systemChanged();
        showSimulated(i18nc("mock", "swappiness would be %1.", value));
        return;
    }
    setBusy(true, i18nc("status", "Setting swappiness to %1…", value));
    auto *watcher = new QFutureWatcher<ActionOutcome>(this);
    QObject::connect(watcher, &QFutureWatcher<ActionOutcome>::finished, this, [watcher, this]() {
        const ActionOutcome r = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        showOutcome(r);
        loadOsHistory();
        refreshSystemOnly();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [value, prev = m_lastSys.memory.swappiness]() {
        return OsHistoryManager::applySwappinessReversible(value, prev);
    }));
}

void TuneController::quickCleanSafeUserOnly()
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the safe items would be cleaned."));
        return;
    }
    QStringList safeUserIds;
    for (const CleanTarget &t : m_targets) {
        // Quick clean only touches caches and old Trash items; junk files are
        // left for the Storage page, where each one can be reviewed.
        if (!t.requiresRoot && t.safety == SafetyLevel::Safe && !t.useTrash) {
            safeUserIds << t.id;
        }
    }
    if (safeUserIds.isEmpty()) {
        showBanner(i18nc("clean", "There is nothing to clean without a password. Open Storage to see the other items."), QStringLiteral("information"));
        return;
    }
    setBusy(true, i18nc("status", "Cleaning…"));
    auto *watcher = new QFutureWatcher<CleanResult>(this);
    QObject::connect(watcher, &QFutureWatcher<CleanResult>::finished, this, [watcher, this]() {
        const CleanResult res = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        const QString summary = cleanSummary(res);
        if (res.removedTargets > 0) {
            Autopilot::appendHistory(QStringLiteral("Quick Clean"), res.freedBytes, summary);
            loadAutopilotState();
        }
        Q_EMIT cleanFinished(res.ok, summary, cleanLog(res), false);
        scanCleanTargets();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [targets = m_targets, safeUserIds]() {
        return CleanEngine::execute(targets, safeUserIds, false);
    }));
}

void TuneController::loadAutopilotState()
{
    const AutopilotConfig cfg = Autopilot::loadConfig();
    m_autopilotMap = {
        {QStringLiteral("enabled"), cfg.enabled},
        {QStringLiteral("diskWarnPercent"), cfg.diskWarnPercent},
        {QStringLiteral("cleanThumbnails"), cfg.cleanThumbnails},
        {QStringLiteral("cleanBrowserCache"), cfg.cleanBrowserCache},
        {QStringLiteral("cleanPlasmaCache"), cfg.cleanPlasmaCache},
        {QStringLiteral("cleanTrash"), cfg.cleanTrash},
        {QStringLiteral("timerActive"), Autopilot::isSystemdTimerActive()},
    };
    m_historyList = Autopilot::recentHistory(50);
    for (QVariant &v : m_historyList) {
        QVariantMap m = v.toMap();
        const QString action = m.value(QStringLiteral("action")).toString();
        m[QStringLiteral("isCleanup")] = !action.startsWith(QLatin1String("Boost"));
        m[QStringLiteral("action")] = actionLabel(action);
        v = m;
    }
    Q_EMIT autopilotChanged();
}

void TuneController::updateAutopilot(bool enabled, int diskWarnPercent, bool cleanThumbs, bool cleanBrowser, bool cleanPlasma, bool cleanTrash)
{
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the settings would be saved."));
        return;
    }
    AutopilotConfig cfg;
    cfg.enabled = enabled;
    cfg.diskWarnPercent = diskWarnPercent;
    cfg.cleanThumbnails = cleanThumbs;
    cfg.cleanBrowserCache = cleanBrowser;
    cfg.cleanPlasmaCache = cleanPlasma;
    cfg.cleanTrash = cleanTrash;
    Autopilot::saveConfig(cfg);
    QString err;
    if (!Autopilot::setSystemdTimerEnabled(enabled, &err)) {
        showBanner(err, QStringLiteral("error"));
    } else {
        showBanner(enabled ? i18nc("autopilot", "Automatic cleanup is on, every Sunday at 10:00.") : i18nc("autopilot", "Settings saved. Automatic cleanup is off."));
    }
    loadAutopilotState();
}

void TuneController::runAutopilotNow()
{
    if (m_busy) {
        return;
    }
    if (m_mockMode) {
        showSimulated(i18nc("mock", "the automatic cleanup would run."));
        return;
    }
    setBusy(true, i18nc("status", "Running the automatic cleanup…"));
    auto *watcher = new QFutureWatcher<QString>(this);
    QObject::connect(watcher, &QFutureWatcher<QString>::finished, this, [watcher, this]() {
        const QString msg = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        showBanner(msg);
        loadAutopilotState();
        scanCleanTargets();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, []() { return Autopilot::runMaintenancePass(false); }));
}
