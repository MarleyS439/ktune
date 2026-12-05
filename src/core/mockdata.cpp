// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "mockdata.h"

#include <QDateTime>
#include <tuple>
#include "sysprobe.h"

namespace KTune
{

SystemSnapshot MockData::systemSnapshot()
{
    SystemSnapshot s;
    s.hostname = QStringLiteral("workstation");
    s.osPrettyName = QStringLiteral("CachyOS Linux");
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
    const QString h = home();
    const auto make = [](const QString &id, const QString &title, const QString &subtitle, const QString &category, SafetyLevel safety, bool root,
                         bool selected, qint64 mib, const QStringList &paths = {}) {
        CleanTarget t;
        t.id = id;
        t.title = title;
        t.subtitle = subtitle;
        t.category = category;
        t.safety = safety;
        t.requiresRoot = root;
        t.defaultSelected = selected;
        t.bytes = mib * 1024 * 1024;
        t.paths = paths;
        t.itemCount = paths.isEmpty() ? 10 : paths.size();
        return t;
    };
    const auto toTrash = [](CleanTarget t) {
        t.useTrash = true;
        t.removeEntries = true;
        return t;
    };
    return {
        make(QStringLiteral("mock_browser"), QStringLiteral("Browser cache"),
             QStringLiteral("Temporary files of Firefox and Chromium. Logins, bookmarks and tabs are kept."), QStringLiteral("safe"),
             SafetyLevel::Safe, false, true, 420, {h + QStringLiteral("/.cache/mozilla/firefox/k3x9.default-release/cache2")}),
        make(QStringLiteral("mock_thumbs"), QStringLiteral("Image and video thumbnails"),
             QStringLiteral("Previews that Dolphin and Gwenview create again when needed."), QStringLiteral("safe"), SafetyLevel::Safe, false, true, 96,
             {h + QStringLiteral("/.cache/thumbnails")}),
        make(QStringLiteral("trash_old"), QStringLiteral("Trash: items deleted more than 30 days ago"),
             QStringLiteral("Deletes them for good. They have been in the Trash for a while, so you probably don't need them back."),
             QStringLiteral("trash"), SafetyLevel::Safe, false, true, 640, {h + QStringLiteral("/.local/share/Trash/files/old-backup.tar")}),
        make(QStringLiteral("mock_journal"), QStringLiteral("System logs"), QStringLiteral("Keeps the newest 50 MB of the system journal."),
             QStringLiteral("safe"), SafetyLevel::Safe, true, true, 180),
        make(QStringLiteral("mock_gradle"), QStringLiteral("Gradle cache"),
             QStringLiteral("Downloaded dependencies; Gradle fetches them again on the next build."), QStringLiteral("dev"), SafetyLevel::Moderate,
             false, false, 2300, {h + QStringLiteral("/.gradle/caches")}),
        make(QStringLiteral("mock_npm"), QStringLiteral("npm packages"), QStringLiteral("Packages saved by npm; downloaded again when needed."),
             QStringLiteral("dev"), SafetyLevel::Moderate, false, false, 310, {h + QStringLiteral("/.npm/_cacache")}),
        make(QStringLiteral("mock_maven"), QStringLiteral("Maven local repository"),
             QStringLiteral("Every library Maven has downloaded. Offline builds stop working until it is filled again."), QStringLiteral("dev"),
             SafetyLevel::Caution, false, false, 690, {h + QStringLiteral("/.m2/repository")}),
        toTrash(make(QStringLiteral("junk_partial"), QStringLiteral("Unfinished downloads"),
                     QStringLiteral("Files ending in .part or .crdownload that were not touched for 3 days or more."), QStringLiteral("junk"),
                     SafetyLevel::Safe, false, true, 35,
                     {h + QStringLiteral("/Downloads/video.mp4.part"), h + QStringLiteral("/Downloads/setup.iso.crdownload")})),
        toTrash(make(QStringLiteral("leftover_mock"), QStringLiteral("Leftovers of oldapp"),
                     QStringLiteral("No installed program has this name. Unchanged for 210 days · ") + h + QStringLiteral("/.config/oldapp"),
                     QStringLiteral("leftover"), SafetyLevel::Caution, false, false, 12, {h + QStringLiteral("/.config/oldapp")})),
    };
}

QList<ProcessEntry> MockData::processes()
{
    const auto mib = [](qint64 v) {
        return v * 1024 * 1024;
    };
    return {
        {1628, QStringLiteral("firefox"), QStringLiteral("/usr/lib/firefox/firefox"), mib(920), 4.2, mib(310), mib(120), QStringLiteral("S"), false, 512 * 1024},
        {1702, QStringLiteral("Isolated Web Co"), QStringLiteral("/usr/lib/firefox/firefox -contentproc -isForBrowser"), mib(610), 2.8, mib(20), 0,
         QStringLiteral("S"), false},
        {1146, QStringLiteral("plasmashell"), QStringLiteral("/usr/bin/plasmashell --no-respawn"), mib(380), 0.6, mib(40), mib(8), QStringLiteral("S"), true},
        {1011, QStringLiteral("kwin_wayland"), QStringLiteral("/usr/bin/kwin_wayland --wayland-fd 7 --socket wayland-0"), mib(210), 1.1, mib(5), 0,
         QStringLiteral("S"), true},
        {2210, QStringLiteral("baloo_file"), QStringLiteral("/usr/lib/kf6/baloo_file"), mib(90), 7.4, mib(800), mib(40), QStringLiteral("S"), false,
         3 * 1024 * 1024},
        {2484, QStringLiteral("code"), QStringLiteral("/opt/visual-studio-code/code --type=renderer"), mib(540), 1.9, mib(60), mib(12), QStringLiteral("S"),
         false},
        {2590, QStringLiteral("java"), QStringLiteral("/usr/lib/jvm/java-21-openjdk/bin/java -Xmx2g org.gradle.launcher.daemon.bootstrap.GradleDaemon"),
         mib(1240), 0.3, mib(220), mib(180), QStringLiteral("S"), false},
        {1320, QStringLiteral("dolphin"), QStringLiteral("/usr/bin/dolphin"), mib(120), 0.0, mib(12), mib(2), QStringLiteral("S"), false},
        {1355, QStringLiteral("konsole"), QStringLiteral("/usr/bin/konsole"), mib(75), 0.1, mib(3), 0, QStringLiteral("S"), false},
        {1, QStringLiteral("systemd"), QStringLiteral("/usr/lib/systemd/systemd --switched-root --system"), mib(14), 0.0, mib(60), mib(30),
         QStringLiteral("S"), true, 0, false},
    };
}

QList<DiskConsumer> MockData::topConsumers()
{
    const QString h = home();
    const QDateTime now = QDateTime::currentDateTime();
    const auto item = [&now](const QString &path, qint64 mib, bool isDir, int ageDays) {
        DiskConsumer dc;
        dc.path = path;
        dc.name = path.section(QLatin1Char('/'), -1);
        dc.bytes = mib * 1024 * 1024;
        dc.isDir = isDir;
        dc.ageDays = ageDays;
        dc.lastModified = now.addDays(-ageDays);
        dc.kind = isDir ? QStringLiteral("dir") : QStringLiteral("file");
        return dc;
    };
    return {
        item(h + QStringLiteral("/.local"), 18200, true, 0),
        item(h + QStringLiteral("/Videos"), 9400, true, 3),
        item(h + QStringLiteral("/Downloads/ubuntu-24.04-desktop-amd64.iso"), 5800, false, 190),
        item(h + QStringLiteral("/Projects"), 4100, true, 1),
        item(h + QStringLiteral("/.thunderbird"), 1500, true, 0),
        item(h + QStringLiteral("/Videos/Holidays 2025.mkv"), 3900, false, 320),
        item(h + QStringLiteral("/Downloads/game-setup.exe"), 1200, false, 95),
        item(h + QStringLiteral("/Pictures/RAW"), 2600, true, 40),
        item(h + QStringLiteral("/Documents/presentation-final.pptx"), 210, false, 60),
    };
}

QList<DiskConsumer> MockData::oldDownloads()
{
    const QString h = home();
    const QDateTime now = QDateTime::currentDateTime();
    QList<DiskConsumer> out;
    for (const auto &[name, mib, age] : {std::tuple{QStringLiteral("ubuntu-24.04-desktop-amd64.iso"), 5800, 190},
                                         std::tuple{QStringLiteral("game-setup.exe"), 1200, 95},
                                         std::tuple{QStringLiteral("drivers.zip"), 340, 120}}) {
        DiskConsumer dc;
        dc.path = h + QStringLiteral("/Downloads/") + name;
        dc.name = name;
        dc.bytes = qint64(mib) * 1024 * 1024;
        dc.ageDays = age;
        dc.lastModified = now.addDays(-age);
        dc.kind = QStringLiteral("old-download");
        out << dc;
    }
    return out;
}

QList<DiskConsumer> MockData::devArtifacts()
{
    const QString h = home();
    const QDateTime now = QDateTime::currentDateTime();
    QList<DiskConsumer> out;
    for (const auto &[rel, mib, age, kind] : {std::tuple{QStringLiteral("Projects/website/node_modules"), 820, 45, QStringLiteral("dev-artifact")},
                                              std::tuple{QStringLiteral("Projects/rust-cli/target"), 1900, 30, QStringLiteral("dev-artifact")},
                                              std::tuple{QStringLiteral("Projects/ml-notebook/.venv"), 2400, 70, QStringLiteral("python-env")}}) {
        DiskConsumer dc;
        dc.path = h + QLatin1Char('/') + rel;
        dc.name = rel.section(QLatin1Char('/'), 1);
        dc.bytes = qint64(mib) * 1024 * 1024;
        dc.isDir = true;
        dc.ageDays = age;
        dc.lastModified = now.addDays(-age);
        dc.kind = kind;
        out << dc;
    }
    return out;
}

QList<DuplicateGroup> MockData::duplicateGroups()
{
    const QString h = home();
    const auto group = [](const QString &hash, qint64 bytes, const QStringList &files) {
        DuplicateGroup g;
        g.hashHex = hash;
        g.fileSize = bytes;
        g.reclaimableBytes = bytes * (files.size() - 1);
        g.files = files; // the copy to keep first
        return g;
    };
    return {
        group(QStringLiteral("a1b2c3d4e5f60718"), 3900LL << 20,
              {h + QStringLiteral("/Videos/Holidays 2025.mkv"), h + QStringLiteral("/Downloads/Holidays 2025 (1).mkv")}),
        group(QStringLiteral("0f1e2d3c4b5a6978"), 48LL << 20,
              {h + QStringLiteral("/Documents/Contract.pdf"), h + QStringLiteral("/Downloads/Contract.pdf"),
               h + QStringLiteral("/Desktop/Contract - copy.pdf")}),
        group(QStringLiteral("9988776655443322"), 12LL << 20,
              {h + QStringLiteral("/Pictures/Family/IMG_2041.jpg"), h + QStringLiteral("/Pictures/Imports/IMG_2041.jpg")}),
    };
}

QList<BrokenEntry> MockData::brokenEntries()
{
    return {
        {QStringLiteral("desktop"), QStringLiteral("/home/user/.local/share/applications/removed-app.desktop"), QStringLiteral("/opt/removed-app/bin"), QStringLiteral("The program it opens is no longer installed")},
        {QStringLiteral("symlink"), QStringLiteral("/home/user/.local/bin/old-tool"), QStringLiteral("/opt/old-tool/run"), QStringLiteral("Points to a file that no longer exists")},
    };
}

QList<StartupItem> MockData::startupItems()
{
    const QString h = home();
    return {
        {QStringLiteral("autostart:org.kde.kdeconnect.daemon.desktop"), QStringLiteral("KDE Connect"),
         QStringLiteral("Connects your phone to the desktop"), QStringLiteral("/usr/bin/kdeconnectd"), QStringLiteral("kdeconnect"),
         QStringLiteral("autostart"), QStringLiteral("/etc/xdg/autostart/org.kde.kdeconnect.daemon.desktop"), true, true, 38LL << 20, 0, false, false},
        {QStringLiteral("autostart:com.nextcloud.desktopclient.nextcloud.desktop"), QStringLiteral("Nextcloud"),
         QStringLiteral("Keeps your files in sync with the cloud"), QStringLiteral("/usr/bin/nextcloud --background"), QStringLiteral("Nextcloud"),
         QStringLiteral("autostart"), h + QStringLiteral("/.config/autostart/com.nextcloud.desktopclient.nextcloud.desktop"), true, true, 120LL << 20, 0,
         false, false},
        {QStringLiteral("autostart:discord.desktop"), QStringLiteral("Discord"), QStringLiteral("Chat and voice"),
         QStringLiteral("/usr/bin/discord --start-minimized"), QStringLiteral("discord"), QStringLiteral("autostart"),
         h + QStringLiteral("/.config/autostart/discord.desktop"), false, false, 0, 0, false, false},
        {QStringLiteral("sys:cups.service"), QStringLiteral("Printing (CUPS)"), QStringLiteral("Print service; only needed with a printer"), QString(),
         QStringLiteral("printer"), QStringLiteral("system-unit"), QStringLiteral("cups.service"), false, false, 0, 0, true, false},
        {QStringLiteral("sys:bluetooth.service"), QStringLiteral("Bluetooth"), QStringLiteral("Bluetooth devices such as headphones and mice"), QString(),
         QStringLiteral("bluetooth"), QStringLiteral("system-unit"), QStringLiteral("bluetooth.service"), true, true, 4LL << 20, 240, true, false},
        {QStringLiteral("sys:docker.service"), QStringLiteral("Docker"), QStringLiteral("Container engine"), QString(), QStringLiteral("docker"),
         QStringLiteral("system-unit"), QStringLiteral("docker.service"), true, true, 85LL << 20, 1900, true, false},
        {QStringLiteral("sys:NetworkManager-wait-online.service"), QStringLiteral("Wait for the network at boot"),
         QStringLiteral("Holds the boot until the network is up"), QString(), QStringLiteral("network-wired"), QStringLiteral("system-unit"),
         QStringLiteral("NetworkManager-wait-online.service"), true, false, 0, 6200, true, false},
        {QStringLiteral("user:syncthing.service"), QStringLiteral("Syncthing"), QStringLiteral("Peer-to-peer file sync"), QString(),
         QStringLiteral("syncthing"), QStringLiteral("user-unit"), QStringLiteral("syncthing.service"), true, true, 46LL << 20, 0, false, false},
    };
}

} // namespace KTune
