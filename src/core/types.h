// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace KTune
{

enum class SafetyLevel {
    Safe = 0,
    Moderate = 1,
    Caution = 2
};

struct CleanTarget {
    QString id;
    QString title;
    QString subtitle;
    QString category; // "safe", "dev", "system", "btrfs"
    SafetyLevel safety = SafetyLevel::Safe;
    bool requiresRoot = false;
    bool defaultSelected = true;
    bool available = true;
    qint64 bytes = 0;
    int itemCount = 0;
    QStringList paths;
    QString commandTag;
    QString detailNote;
    bool useTrash = false;      // moved to the Trash (reversible) instead of deleted
    bool removeEntries = false; // each path is removed itself, not only its contents
};

struct CleanResult {
    bool ok = true;
    bool aborted = false;
    qint64 freedBytes = 0;
    int removedTargets = 0;
    QString snapshotCreated;
    QString log;
    QStringList errors;
    bool dryRun = false;  // nothing was changed; the log says what would happen
    int movedToTrash = 0;
    qint64 trashedBytes = 0; // only freed when the Trash is emptied
    int skipped = 0;      // paths left alone because they changed or are in use
    QString manifestPath; // where the list of removed paths was saved
};

struct BootBlameEntry {
    QString unit;
    int durationMs = 0;
};

struct DiskMountInfo {
    QString mountPoint;
    QString device;
    QString fsType;
    qint64 totalBytes = 0;
    qint64 freeBytes = 0;
    qint64 usedBytes = 0;
    int usedPercent = 0;
    bool isBtrfs = false;
    bool isReadOnly = false;
};

struct PhysicalDiskInfo {
    QString name;       // nvme0n1, sda
    QString model;      // SAMSUNG MZALQ256HAJD-000L2
    QString transport;  // nvme, sata, usb
    bool rotational = false;
    QString sizeText;
    double tempC = 0.0; // from hwmon if available
};

struct PciDeviceInfo {
    QString slot;
    QString deviceClass;
    QString description;
};

struct UsbDeviceInfo {
    QString busDevice;
    QString usbId;
    QString description;
};

struct MemoryBreakdown {
    qint64 totalBytes = 0;
    qint64 activeAppBytes = 0;     // Used excluding reclaimable page cache
    qint64 cacheReclaimBytes = 0;  // Buffers + Cached + SReclaimable - Shmem
    qint64 freeBytes = 0;
    qint64 availableBytes = 0;
    qint64 swapTotalBytes = 0;
    qint64 swapUsedBytes = 0;
    qint64 zramDiskSizeBytes = 0;
    qint64 zramOrigDataBytes = 0;
    qint64 zramComprDataBytes = 0;
    int swappiness = 60;
};

struct PowerTelemetry {
    bool acOnline = false;
    bool acKnown = false;
    bool hasBattery = false;
    QString batteryStatus;
    int batteryCapacityPct = 0;
    double batteryHealthPct = 0.0;
    double batteryFullWh = 0.0;
    double batteryDesignWh = 0.0;
    double batteryEnergyNowWh = 0.0;
    double batteryVoltageV = 0.0;
    double batteryRateW = 0.0; // >0 when discharging or charging
    int batteryCycles = 0;
    QString batteryModel;
    QString batteryTech;
    double cpuPackageWatts = -1.0; // -1 = restricted/not exposed without root
    int raplPl1Watts = 0;
    int raplPl2Watts = 0;
};

struct HealthCheckItem {
    QString id;
    QString title;
    QString statusText;
    QString detailText;
    QString category;
    bool healthy = false;
    bool actionable = true;
    QString actionId;
};

struct SensorReading {
    QString label;
    double tempC = 0.0;
};

struct FailedUnit {
    QString unit;
    QString description;
    bool userScope = false; // systemctl --user
};

struct BootLogError {
    QString time;    // HH:MM:SS of the last occurrence
    QString source;  // program that logged it
    QString message;
    int count = 1;   // identical messages are merged
};

struct VaapiCodecSupport {
    QString codec;
    bool decode = false;
    bool encode = false;
};

struct SystemSnapshot {
    QString hostname;
    QString osPrettyName;
    QString kernelVersion;
    QString architecture;
    QString uptimeText;
    QString desktopEnv;

    // Board / BIOS
    QString sysVendor;
    QString productName;
    QString biosVersion;
    QString biosDate;
    QString boardName;

    // CPU
    QString cpuVendor;
    QString cpuModel;
    QString cpuFamilyModelStepping;
    QString cpuMicrocode;
    QString cpuBogoMips;
    QString cpuAddressSizes;
    QString cpuDriver;
    int cpuCores = 0;
    int cpuThreads = 0;
    double cpuCurMhz = 0.0;
    double cpuMinMhz = 0.0;
    double cpuMaxMhz = 0.0;
    QString cpuPerCoreMhzText;
    QString cpuL1Cache;
    QString cpuL2Cache;
    QString cpuL3Cache;
    QString virtualization;
    bool cpuSmtActive = false;
    bool cpuTurboEnabled = true;
    double cpuTempC = 0.0;
    QString cpuGovernor;
    QString cpuAvailGovernors;
    QString cpuEpp;
    QString cpuAvailEpp;
    QString cpuVulnerabilities;
    QStringList cpuFlags;
    QString powerProfile;
    QList<SensorReading> sensors;

    // GPU / Media / Audio
    QString gpuName;
    QString gpuDriver;
    QString gpuOpenGl;
    QString gpuVulkan;
    QString gpuVramText;
    int gpuActMhz = 0;
    int gpuCurMhz = 0;
    int gpuMaxMhz = 0;
    int gpuBoostMhz = 0;
    bool vaapiReady = false;
    QString vaapiDriver;
    QList<VaapiCodecSupport> vaapiCodecs;
    bool firefoxVaapiConfigured = false;
    bool firefoxAv1Disabled = false;
    QString audioCard;
    bool pipewireActive = false;

    // Detailed Memory & Power
    MemoryBreakdown memory;
    PowerTelemetry power;

    // Hardware inventory
    QList<PhysicalDiskInfo> physicalDisks;
    QList<PciDeviceInfo> pciDevices;
    QList<UsbDeviceInfo> usbDevices;

    // Boot, Security & Services Health
    QString bootTotalText;
    QString bootUserspaceText;
    double bootTotalSecs = 0.0;
    QList<BootBlameEntry> bootBlameTop;
    QString scxScheduler;
    QString scxMode;
    bool scxLoaderEnabled = false;
    bool earlyoomActive = false;
    bool earlyoomEnabled = false;  // enabled at boot (independent of running)
    bool earlyoomInstalled = false;
    bool earlyoomProtectsWayland = false;
    bool waitOnlineEnabled = false;
    bool wifiPowerSaveOn = false;
    bool wifiPowersaveConfOff = false;
    bool hasWifi = false;          // a wireless interface exists
    bool scxAvailable = false;     // scxctl (sched_ext) is installed
    bool fullProbe = false;        // false for the instant collectFast() snapshot
    bool fstrimTimerEnabled = false;
    bool firewallActive = false;
    QString firewallName;
    QList<FailedUnit> failedUnits;
    QList<BootLogError> recentBootErrors;

    bool balooRunning = false;
    qint64 balooIndexBytes = 0;
    bool balooExcludesDevDirs = false;
    bool snapperPresent = false;
    int snapperCount = 0;
    int healthScore = 0;
    QList<DiskMountInfo> mounts;
    QList<HealthCheckItem> checks;
};

struct DiskConsumer {
    QString path;
    QString name;
    qint64 bytes = 0;
    bool isDir = false;
    QDateTime lastModified;
    int ageDays = 0;
    QString kind;
};

struct DuplicateGroup {
    QString hashHex;
    qint64 fileSize = 0;
    qint64 reclaimableBytes = 0;
    QStringList files; // the suggested copy to keep comes first
};

struct StartupItem {
    QString id;
    QString name;
    QString description;
    QString exec;
    QString iconName;
    QString sourceKind;
    QString filePath;
    bool enabled = true;
    bool active = false;
    qint64 memoryBytes = 0;
    int bootImpactMs = 0;
    bool requiresRoot = false;
    bool essentialWarning = false;
};

struct WifiProfileAudit {
    QString name;
    bool active = false;
    QString ipv4Dns;
    QString ipv6Method;
    QString dotMode;
    bool ignoreAutoDns = false;
    bool hasIssue = false;
    QString issueNote;
};

struct ListeningPort {
    QString proto;
    QString address;
    QString port;
    QString exposure;
};

struct ConnectivityProbeResult {
    bool dnsOk = false;
    int dnsLatencyMs = -1;
    bool ipv4Ok = false;
    int ipv4LatencyMs = -1;
    bool ipv6Ok = false;
    int ipv6LatencyMs = -1;
    QString diagnosis;
};

struct NetworkSnapshot {
    QString activeIface;
    QString activeSsid;
    QString wifiChip;
    int signalDbm = 0;
    int signalPct = 0;
    int freqMhz = 0;
    QString bandText;
    QString bitrateText;
    QString regCountryGlobal;
    QString regCountryPhy;
    bool powerSaveOn = false;
    QString ipv4Address;
    QString ipv6Address;
    QString gateway;
    QStringList activeDnsServers;
    bool dotActive = false;
    bool firewallActive = false;
    QString firewallName;
    QList<WifiProfileAudit> wifiProfiles;
    QList<ListeningPort> listeningPorts;
};

struct ProcessEntry {
    int pid = 0;
    QString name;
    QString commandLine;
    qint64 rssBytes = 0;
    double cpuPercent = 0.0;
    qint64 ioReadBytes = 0;
    qint64 ioWriteBytes = 0;
    QString state;
    bool isProtected = false; // kwin_wayland, plasmashell, systemd, init
    qint64 ioRateBytes = 0;   // read + write per second since the previous sample
    bool ownedByUser = true;  // ending other users' processes needs the password
};

struct ProcessTotals {
    double cpuPercent = 0.0; // whole machine, 0-100
    qint64 memUsedBytes = 0;
    qint64 memTotalBytes = 0;
    int processCount = 0;
    int cpuCount = 1;
};

struct BrokenEntry {
    QString kind; // "desktop", "symlink"
    QString path;
    QString targetOrExec;
    QString reason;
};

struct PackageIntegrityIssue {
    QString packageName;
    QString details;
};

struct BoostProfileSpec {
    QString id; // "balanced", "dev", "gaming", "battery"
    QString name;
    QString subtitle;
    QString tradeoffWarning;
    QString targetPowerProfile;
    QString targetScxScheduler;
    QString targetScxMode;
    bool pauseBaloo = false;
    QString commandPreview;
};

struct BoostRollbackState {
    bool active = false;
    QString activeProfileId;
    QString activeProfileName;
    QString appliedAtIso;
    QString previousPowerProfile;
    QString previousScxScheduler;
    QString previousScxMode;
    bool balooWasRunning = false;
};

} // namespace KTune
