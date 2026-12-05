// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "mockdata.h"
#include "sysprobe.h"

namespace KTune
{

SystemSnapshot MockData::systemSnapshot()
{
    SystemSnapshot s;
    s.hostname = QStringLiteral("ktune-sandbox");
    s.osPrettyName = QStringLiteral("CachyOS Linux (Mock Simulation)");
    s.kernelVersion = QStringLiteral("7.3.5-2-cachyos");
    s.architecture = QStringLiteral("x86_64");
    s.uptimeText = QStringLiteral("2h 41m");
    s.desktopEnv = QStringLiteral("KDE (wayland)");
    s.sysVendor = QStringLiteral("LENOVO");
    s.productName = QStringLiteral("IdeaPad S145-15IIL (Mock)");
    s.biosVersion = QStringLiteral("DKCN55WW");
    s.biosDate = QStringLiteral("05/24/2022");
    s.boardName = QStringLiteral("LNVNB161216");
    s.cpuVendor = QStringLiteral("GenuineIntel");
    s.cpuModel = QStringLiteral("Intel(R) Core(TM) i5-1035G1 CPU @ 1.00GHz");
    s.cpuFamilyModelStepping = QStringLiteral("Family 6 · Model 126 · Stepping 5");
    s.cpuMicrocode = QStringLiteral("0xce");
    s.cpuBogoMips = QStringLiteral("2380.80");
    s.cpuAddressSizes = QStringLiteral("39 bits physical, 48 bits virtual");
    s.cpuDriver = QStringLiteral("intel_pstate");
    s.cpuCores = 4;
    s.cpuThreads = 8;
    s.cpuCurMhz = 2400;
    s.cpuMinMhz = 400;
    s.cpuMaxMhz = 3600;
    s.cpuPerCoreMhzText = QStringLiteral("3299 / 2100 / 1850 / 1600 MHz");
    s.cpuL1Cache = QStringLiteral("192 KiB D (4×48K) / 128 KiB I (4×32K)");
    s.cpuL2Cache = QStringLiteral("2 MiB (4×512K)");
    s.cpuL3Cache = QStringLiteral("6 MiB");
    s.virtualization = QStringLiteral("Intel VT-x");
    s.cpuSmtActive = true;
    s.cpuTurboEnabled = true;
    s.cpuTempC = 54.0;
    s.cpuGovernor = QStringLiteral("powersave");
    s.cpuAvailGovernors = QStringLiteral("performance, powersave");
    s.cpuEpp = QStringLiteral("balance_performance");
    s.cpuAvailEpp = QStringLiteral("default, performance, balance_performance, balance_power, power");
    s.cpuVulnerabilities = QStringLiteral("Meltdown/L1TF/MDS: Not affected · Spectre v2/Retbleed: Mitigated");
    s.cpuFlags = {QStringLiteral("AVX2"), QStringLiteral("AVX512F"), QStringLiteral("AES"), QStringLiteral("VMX")};
    s.powerProfile = QStringLiteral("balanced");
    s.sensors = {{QStringLiteral("coretemp · Package"), 54.0}, {QStringLiteral("nvme · Composite"), 44.5}};
    s.gpuName = QStringLiteral("Mesa Intel(R) UHD Graphics (ICL GT1)");
    s.gpuDriver = QStringLiteral("i915");
    s.gpuOpenGl = QStringLiteral("4.6 (Core Profile) Mesa 26.3.1");
    s.gpuVulkan = QStringLiteral("1.4.363");
    s.gpuVramText = QStringLiteral("11747 MB (Unified)");
    s.gpuActMhz = 450;
    s.gpuCurMhz = 450;
    s.gpuMaxMhz = 1050;
    s.gpuBoostMhz = 1050;
    s.vaapiReady = true;
    s.vaapiDriver = QStringLiteral("Intel iHD 26.3.5");
    s.vaapiCodecs = {
        {QStringLiteral("H.264 / AVC"), true, true},
        {QStringLiteral("VP9 (YouTube)"), true, false},
        {QStringLiteral("HEVC / H.265"), true, true},
        {QStringLiteral("AV1"), false, false},
    };
    s.firefoxVaapiConfigured = true;
    s.firefoxAv1Disabled = true;
    s.audioCard = QStringLiteral("HDA-Intel PCH (PipeWire 1.6)");
    s.pipewireActive = true;

    s.memory.totalBytes = 12LL * 1024 * 1024 * 1024;
    s.memory.activeAppBytes = 4200LL * 1024 * 1024;
    s.memory.cacheReclaimBytes = 2800LL * 1024 * 1024;
    s.memory.freeBytes = 5288LL * 1024 * 1024;
    s.memory.availableBytes = 8088LL * 1024 * 1024;
    s.memory.zramDiskSizeBytes = 11500LL * 1024 * 1024;
    s.memory.zramOrigDataBytes = 1200LL * 1024 * 1024;
    s.memory.zramComprDataBytes = 320LL * 1024 * 1024;
    s.memory.swappiness = 150;

    s.power.acOnline = true;
    s.power.acKnown = true;
    s.power.hasBattery = true;
    s.power.batteryStatus = QStringLiteral("Not charging");
    s.power.batteryCapacityPct = 99;
    s.power.batteryHealthPct = 67.8;
    s.power.batteryFullWh = 20.3;
    s.power.batteryDesignWh = 30.0;
    s.power.batteryEnergyNowWh = 20.2;
    s.power.batteryVoltageV = 8.11;
    s.power.batteryCycles = 700;
    s.power.batteryModel = QStringLiteral("LGC L16L2PB2");
    s.power.batteryTech = QStringLiteral("lithium-polymer");
    s.power.raplPl1Watts = 30;
    s.power.raplPl2Watts = 51;

    s.physicalDisks = {
        {QStringLiteral("nvme0n1"), QStringLiteral("SAMSUNG MZALQ256HAJD-000L2"), QStringLiteral("nvme"), false, QStringLiteral("238.5G"), 44.5},
        {QStringLiteral("sda"), QStringLiteral("ST1000LM024 HN-M101MBB"), QStringLiteral("sata"), true, QStringLiteral("931.5G"), 0.0},
    };
    s.pciDevices = {
        {QStringLiteral("00:02.0"), QStringLiteral("VGA compatible controller"), QStringLiteral("Intel Corporation Iris Plus Graphics G1 (Ice Lake) (rev 07)")},
        {QStringLiteral("02:00.0"), QStringLiteral("Network controller"), QStringLiteral("Qualcomm Atheros QCA9377 802.11ac Wireless Network Adapter")},
    };
    s.usbDevices = {
        {QStringLiteral("Bus 001 Device 002"), QStringLiteral("0cf3:e500"), QStringLiteral("Qualcomm Atheros Communications Bluetooth 4.2")},
    };
    s.mounts = {
        {QStringLiteral("/"), QStringLiteral("/dev/nvme0n1p2"), QStringLiteral("btrfs"), 235LL << 30, 96LL << 30, 139LL << 30, 59, true, false},
        {QStringLiteral("/boot"), QStringLiteral("/dev/nvme0n1p1"), QStringLiteral("vfat"), 4LL << 30, 3800LL << 20, 200LL << 20, 5, false, false},
        {QStringLiteral("/mnt/hd"), QStringLiteral("/dev/sda2"), QStringLiteral("ext4"), 916LL << 30, 424LL << 30, 492LL << 30, 54, false, false},
    };
    s.bootTotalText = QStringLiteral("15.4s");
    s.bootUserspaceText = QStringLiteral("4.1s");
    s.bootTotalSecs = 15.4;
    s.bootBlameTop = {{QStringLiteral("systemd-journald.service"), 380}, {QStringLiteral("NetworkManager.service"), 310}};
    s.scxScheduler = QStringLiteral("Bpfland");
    s.scxMode = QStringLiteral("Auto");
    s.scxLoaderEnabled = true;
    s.earlyoomActive = true;
    s.earlyoomEnabled = true;
    s.earlyoomInstalled = true;
    s.earlyoomProtectsWayland = true;
    s.fstrimTimerEnabled = true;
    s.firewallActive = true;
    s.firewallName = QStringLiteral("UFW");
    s.snapperPresent = true;
    s.snapperCount = 6;
    s.hasWifi = true;
    s.wifiPowerSaveOn = true;      // sample issue: Wi-Fi power saving on
    s.waitOnlineEnabled = true;    // sample issue: boot waits for the network
    s.scxAvailable = true;
    s.balooRunning = true;
    s.balooExcludesDevDirs = true;
    s.recentBootErrors = {
        {QStringLiteral("20:10:11"), QStringLiteral("bluetoothd"), QStringLiteral("Failed to set mode: Failed (0x03)"), 2},
        {QStringLiteral("20:10:04"), QStringLiteral("kernel"), QStringLiteral("ath10k_pci 0000:02:00.0: Direct firmware load failed with error -2"), 1},
    };
    s.fullProbe = true;
    SysProbe::buildHealthChecks(s);
    return s;
}

NetworkSnapshot MockData::networkSnapshot()
{
    NetworkSnapshot ns;
    ns.activeIface = QStringLiteral("wlan0");
    ns.activeSsid = QStringLiteral("MOCK_5G");
    ns.wifiChip = QStringLiteral("Qualcomm Atheros QCA9377 802.11ac");
    ns.signalDbm = -58;
    ns.signalPct = 84;
    ns.freqMhz = 5240;
    ns.bandText = QStringLiteral("5 GHz");
    ns.bitrateText = QStringLiteral("433.3 MBit/s");
    ns.regCountryGlobal = QStringLiteral("BR");
    ns.regCountryPhy = QStringLiteral("BR");
    ns.ipv4Address = QStringLiteral("192.168.1.50/24");
    ns.gateway = QStringLiteral("192.168.1.1");
    ns.activeDnsServers = {QStringLiteral("192.168.1.1")};
    ns.firewallActive = true;
    ns.firewallName = QStringLiteral("UFW");
    return ns;
}

QList<CleanTarget> MockData::cleanTargets()
{
    const auto make = [](const QString &id, const QString &title, const QString &subtitle, SafetyLevel safety, bool root, bool selected, qint64 mib) {
        CleanTarget t;
        t.id = id;
        t.title = title;
        t.subtitle = subtitle;
        t.category = safety == SafetyLevel::Moderate ? QStringLiteral("dev") : QStringLiteral("safe");
        t.safety = safety;
        t.requiresRoot = root;
        t.defaultSelected = selected;
        t.bytes = mib * 1024 * 1024;
        t.itemCount = 10;
        return t;
    };
    const auto junk = [](const QString &id, const QString &title, const QString &category, SafetyLevel safety, bool selected,
                         const QStringList &paths, qint64 mib) {
        CleanTarget t;
        t.id = id;
        t.title = title;
        t.subtitle = QStringLiteral("Simulated item");
        t.category = category;
        t.safety = safety;
        t.defaultSelected = selected;
        t.useTrash = true;
        t.removeEntries = true;
        t.paths = paths;
        t.bytes = mib * 1024 * 1024;
        t.itemCount = paths.size();
        return t;
    };
    return {
        make(QStringLiteral("mock_browser"), QStringLiteral("Browser cache"), QStringLiteral("Simulated item"), SafetyLevel::Safe, false, true, 420),
        make(QStringLiteral("mock_journal"), QStringLiteral("System logs"), QStringLiteral("Simulated item"), SafetyLevel::Safe, true, true, 180),
        make(QStringLiteral("mock_gradle"), QStringLiteral("Gradle cache"), QStringLiteral("Simulated item"), SafetyLevel::Moderate, false, false, 2300),
        make(QStringLiteral("mock_maven"), QStringLiteral("Maven local repository"), QStringLiteral("Simulated item"), SafetyLevel::Caution, false, false, 690),
        junk(QStringLiteral("junk_partial"), QStringLiteral("Unfinished downloads"), QStringLiteral("junk"), SafetyLevel::Safe, true,
             {QStringLiteral("/home/user/Downloads/video.mp4.part"), QStringLiteral("/home/user/Downloads/setup.iso.crdownload")}, 35),
        junk(QStringLiteral("leftover_mock"), QStringLiteral("Leftovers of oldapp"), QStringLiteral("leftover"), SafetyLevel::Caution, false,
             {QStringLiteral("/home/user/.config/oldapp")}, 12),
    };
}

QList<ProcessEntry> MockData::processes()
{
    return {
        {1628, QStringLiteral("firefox"), QStringLiteral("/usr/lib/firefox/firefox"), 920LL * 1024 * 1024, 14.2, 0, 0, QStringLiteral("Ssl"), false},
        {1146, QStringLiteral("plasmashell"), QStringLiteral("/usr/bin/plasmashell"), 380LL * 1024 * 1024, 2.1, 0, 0, QStringLiteral("Ssl"), true},
        {2210, QStringLiteral("baloo_file"), QStringLiteral("/usr/lib/kf6/baloo_file"), 90LL * 1024 * 1024, 31.0, 800LL << 20, 40LL << 20, QStringLiteral("Ssl"), false},
    };
}

QList<BrokenEntry> MockData::brokenEntries()
{
    return {
        {QStringLiteral("desktop"), QStringLiteral("/home/mock/.local/share/applications/removed-app.desktop"), QStringLiteral("/opt/removed-app/bin"), QStringLiteral("Program missing (simulated)")},
        {QStringLiteral("symlink"), QStringLiteral("/home/mock/.local/bin/old-tool"), QStringLiteral("/opt/old-tool/run"), QStringLiteral("Target missing (simulated)")},
    };
}

QList<StartupItem> MockData::startupItems()
{
    return {
        {QStringLiteral("autostart:mock.desktop"), QStringLiteral("Mock Cloud"), QStringLiteral("Simulated startup entry"), QStringLiteral("/usr/bin/mock"), QStringLiteral("cloud"), QStringLiteral("autostart"), QStringLiteral("/tmp/mock.desktop"), true, true, 120LL << 20, 0, false, false},
        {QStringLiteral("sys:cups.service"), QStringLiteral("Printing (CUPS)"), QStringLiteral("Simulated service"), QString(), QStringLiteral("printer"), QStringLiteral("system-unit"), QStringLiteral("cups.service"), false, false, 0, 0, true, false},
        {QStringLiteral("sys:bluetooth.service"), QStringLiteral("Bluetooth"), QStringLiteral("Simulated service"), QString(), QStringLiteral("bluetooth"), QStringLiteral("system-unit"), QStringLiteral("bluetooth.service"), true, true, 4LL << 20, 240, true, false},
    };
}

} // namespace KTune
