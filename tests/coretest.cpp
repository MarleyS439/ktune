// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "boostmanager.h"
#include "cleanengine.h"
#include "diskscanner.h"
#include "integritychecker.h"
#include "junkscanner.h"
#include "mockdata.h"
#include "netprobe.h"
#include "optimizer.h"
#include "pathguard.h"
#include "oshistory.h"
#include "processmonitor.h"
#include "servicemanager.h"
#include "sysprobe.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace KTune;

class CoreTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void processNamesWithSpacesAreKept()
    {
        const auto list = ProcessMonitor::parsePsOutput(QStringLiteral("  812 Isolated Web Co  3.5 204800 Sl   /usr/lib/firefox/firefox -contentproc\n"
                                                                       " 1059 plasmashell      1.9 304000 Ssl  /usr/bin/plasmashell --no-respawn\n"
                                                                       "   42 kworker/0:1      0.0      0 I    [kworker/0:1]\n"));
        QCOMPARE(list.size(), 2); // kernel threads use no memory
        QCOMPARE(list.at(0).pid, 812);
        QCOMPARE(list.at(0).name, QStringLiteral("Isolated Web Co"));
        QCOMPARE(list.at(0).cpuPercent, 3.5);
        QCOMPARE(list.at(0).rssBytes, qint64(204800) * 1024);
        QCOMPARE(list.at(0).commandLine, QStringLiteral("/usr/lib/firefox/firefox -contentproc"));
        QVERIFY(!list.at(0).isProtected);
        QVERIFY(list.at(1).isProtected);
    }

    void failedUnitsKeepDescriptionAndScope()
    {
        const auto list = SysProbe::parseFailedUnits(QStringLiteral("app-pcloud@autostart.service loaded failed failed pCloud Drive\n"
                                                                    "● foo.service loaded failed failed\n\n"),
                                                     true);
        QCOMPARE(list.size(), 2);
        QCOMPARE(list.at(0).unit, QStringLiteral("app-pcloud@autostart.service"));
        QCOMPARE(list.at(0).description, QStringLiteral("pCloud Drive"));
        QVERIFY(list.at(0).userScope);
        QCOMPARE(list.at(1).description, QStringLiteral("foo.service"));
    }

    void bootErrorsAreMergedNewestFirst()
    {
        const auto list = SysProbe::parseBootErrors(QStringLiteral("dez 03 19:57:41 host kernel: Disabling IRQ #9\n"
                                                                   "dez 03 20:01:00 host bluetoothd[812]: Failed to set mode\n"
                                                                   "dez 03 20:04:13 host bluetoothd[812]: Failed to set mode\n"));
        QCOMPARE(list.size(), 2);
        QCOMPARE(list.at(0).source, QStringLiteral("bluetoothd"));
        QCOMPARE(list.at(0).time, QStringLiteral("20:04:13"));
        QCOMPARE(list.at(0).count, 2);
        QCOMPARE(list.at(1).message, QStringLiteral("Disabling IRQ #9"));
    }

    void cleanSafetyGuardsRejectDangerousPaths()
    {
        const QString home = QStringLiteral("/home/tester");
        QVERIFY(!CleanEngine::isSafeCleanPath(QStringLiteral("/"), home));
        QVERIFY(!CleanEngine::isSafeCleanPath(home, home));
        QVERIFY(!CleanEngine::isSafeCleanPath(home + QStringLiteral("/.cache"), home));
        QVERIFY(!CleanEngine::isSafeCleanPath(home + QStringLiteral("/.ssh"), home));
        QVERIFY(!CleanEngine::isSafeCleanPath(home + QStringLiteral("/.gnupg"), home));
        QVERIFY(!CleanEngine::isSafeCleanPath(home + QStringLiteral("/Projetos/app/.git"), home));
        QVERIFY(!CleanEngine::isSafeCleanPath(home + QStringLiteral("/.mozilla/firefox/prof/cookies.sqlite"), home));
        QVERIFY(!CleanEngine::isSafeCleanPath(home + QStringLiteral("/.local/share/ktasks/ktasks.db"), home));
        QVERIFY(!CleanEngine::isSafeCleanPath(home + QStringLiteral("/.cache/../../../etc/passwd"), home));

        QVERIFY(CleanEngine::isSafeCleanPath(home + QStringLiteral("/.cache/thumbnails"), home));
        QVERIFY(CleanEngine::isSafeCleanPath(home + QStringLiteral("/.local/share/Trash/files"), home));
        QVERIFY(CleanEngine::isSafeCleanPath(home + QStringLiteral("/Projetos/foo/node_modules"), home));
        QVERIFY(CleanEngine::isSafeCleanPath(home + QStringLiteral("/Projetos/foo/build"), home));
        QVERIFY(CleanEngine::isSafeCleanPath(home + QStringLiteral("/Downloads/old.iso"), home));
    }

    void duplicateScannerFindsExactMatchesAndSkipsDifferentContentSameSize()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        auto writeBytes = [&](const QString &rel, const QByteArray &data) {
            QFile f(dir.filePath(rel));
            QVERIFY(f.open(QIODevice::WriteOnly));
            QCOMPARE(f.write(data), data.size());
        };

        const QByteArray payloadA(4096, 'A');
        QByteArray payloadB(4096, 'A');
        payloadB[2048] = 'B'; // identical start/end & size, differs only in middle

        QDir(dir.path()).mkpath(QStringLiteral("sub"));
        writeBytes(QStringLiteral("orig.bin"), payloadA);
        writeBytes(QStringLiteral("sub/copy.bin"), payloadA);
        writeBytes(QStringLiteral("diff_mid.bin"), payloadB);

        const auto groups = DiskScanner::scanDuplicates(dir.path(), 1024, 10);
        QCOMPARE(groups.size(), 1);
        QCOMPARE(groups.first().files.size(), 2);
        QCOMPARE(groups.first().reclaimableBytes, 4096);
    }

    void parsersHandleRealOutputs()
    {
        QString total, userspace;
        double secs = 0.0;
        QVERIFY(SysProbe::parseBootTimeOutput(
            QStringLiteral("Startup finished in 2.555s (firmware) + 5.540s (loader) + 1.282s (kernel) + 2.704s (initrd) + 9.514s (userspace) = 21.598s"),
            total, userspace, secs));
        QCOMPARE(total, QStringLiteral("21.6s"));
        QCOMPARE(userspace, QStringLiteral("9.5s"));
        QVERIFY(qAbs(secs - 21.598) < 0.01);

        const auto blame = SysProbe::parseBootBlameOutput(
            QStringLiteral("5.221s NetworkManager-wait-online.service\n4.510s dev-tpm0.device\n820ms mariadb.service\n"), 5);
        QCOMPARE(blame.size(), 2);
        QCOMPARE(blame.at(0).unit, QStringLiteral("NetworkManager-wait-online.service"));
        QCOMPARE(blame.at(0).durationMs, 5221);
        QCOMPARE(blame.at(1).unit, QStringLiteral("mariadb.service"));
        QCOMPARE(blame.at(1).durationMs, 820);

        qint64 orig = 0, compr = 0;
        QVERIFY(SysProbe::parseZramMmStat(QStringLiteral("2254857830 564974387 588513280 0 11800 0 0"), orig, compr));
        QCOMPARE(orig, 2254857830LL);
        QCOMPARE(compr, 564974387LL);

        QString sched, mode;
        QVERIFY(SysProbe::parseScxCtlGet(QStringLiteral("running Bpfland in Auto mode"), sched, mode));
        QCOMPARE(sched, QStringLiteral("Bpfland"));
        QCOMPARE(mode, QStringLiteral("Auto"));
        QVERIFY(!SysProbe::parseScxCtlGet(QStringLiteral("no scx scheduler running"), sched, mode));

        QCOMPARE(CleanEngine::parseJournalDiskUsageBytes(QStringLiteral("Archived and active journals take up 49M in the file system.")), 49LL * 1024 * 1024);

        int cnt = 0;
        QCOMPARE(CleanEngine::parsePacCacheDryRunBytes(QStringLiteral("==> finished: 12 candidate packages (disk space saved: 450.5 MiB)"), &cnt),
                 qint64(450.5 * 1024 * 1024));
        QCOMPARE(cnt, 12);
        QCOMPARE(CleanEngine::parsePacCacheDryRunBytes(QStringLiteral("==> no candidate packages found for pruning"), &cnt), 0LL);
        QCOMPARE(cnt, 0);
        // Real output of current pacman-contrib
        QCOMPARE(CleanEngine::parsePacCacheDryRunBytes(QStringLiteral("==> finished dry run: 4 candidates (disk space saved: 150.96 MiB)"), &cnt),
                 qint64(150.96 * 1024 * 1024));
        QCOMPARE(cnt, 4);
    }

    void desktopAutostartAndBalooHelpers()
    {
        const QString desktop = QStringLiteral(
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Example Cloud\n"
            "Exec=/usr/bin/example\n");
        const auto parsed = ServiceManager::parseDesktopEntry(desktop, QStringLiteral("/tmp/ex.desktop"));
        QCOMPARE(parsed.name, QStringLiteral("Example Cloud"));
        QVERIFY(parsed.enabled);

        const QString disabled = ServiceManager::toggleDesktopHiddenIni(desktop, false);
        const auto parsedOff = ServiceManager::parseDesktopEntry(disabled, QStringLiteral("/tmp/ex.desktop"));
        QVERIFY(!parsedOff.enabled);

        const QString reenabled = ServiceManager::toggleDesktopHiddenIni(disabled, true);
        const auto parsedOn = ServiceManager::parseDesktopEntry(reenabled, QStringLiteral("/tmp/ex.desktop"));
        QVERIFY(parsedOn.enabled);

        const QString merged = Optimizer::mergeBalooExclusions(QStringLiteral("[Basic Settings]\nIndexing-Enabled=true\n[General]\nexclude filters=*~,.git\n"));
        QVERIFY(merged.contains(QLatin1String("*node_modules*")));
        QVERIFY(merged.contains(QLatin1String("*build*")));
        QVERIFY(merged.contains(QLatin1String("*~")));
    }

    void netProbeParsersWork()
    {
        QCOMPARE(NetProbe::signalDbmToPercent(-76), 48);
        QCOMPARE(NetProbe::signalDbmToPercent(-30), 100);
        QCOMPARE(NetProbe::signalDbmToPercent(-100), 0);

        QString g, p;
        NetProbe::parseIwRegGet(QStringLiteral("global\ncountry BR: DFS-FCC\nphy#0\ncountry 99: DFS-UNSET\n"), g, p);
        QCOMPARE(g, QStringLiteral("BR"));
        QCOMPARE(p, QStringLiteral("99"));

        const auto ports = NetProbe::parseSsListening(QStringLiteral(
            "Netid State Recv-Q Send-Q Local Address:Port Peer Address:Port\n"
            "tcp LISTEN 0 128 0.0.0.0:22 0.0.0.0:*\n"
            "udp UNCONN 0 0 127.0.0.53%lo:53 0.0.0.0:*\n"));
        QCOMPARE(ports.size(), 2);
        QCOMPARE(ports.at(0).port, QStringLiteral("22"));
        QCOMPARE(ports.at(1).port, QStringLiteral("53"));
    }

    void integrityCheckersDetectBrokenLinksDesktopAndPacman()
    {
        QString resolved;
        QVERIFY(!IntegrityChecker::isDesktopExecMissing(QStringLiteral("env FOO=1 /bin/sh -c true"), &resolved));
        QCOMPARE(resolved, QStringLiteral("/bin/sh"));
        QVERIFY(IntegrityChecker::isDesktopExecMissing(QStringLiteral("\"/nonexistent/path/to/ktune-missing-bin\" --flag"), &resolved));

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QVERIFY(QFile::link(tmp.filePath(QStringLiteral("missing-target")), tmp.filePath(QStringLiteral("dead-link"))));
        QFile realFile(tmp.filePath(QStringLiteral("real.txt")));
        QVERIFY(realFile.open(QIODevice::WriteOnly));
        realFile.write("ok");
        realFile.close();
        QVERIFY(QFile::link(tmp.filePath(QStringLiteral("real.txt")), tmp.filePath(QStringLiteral("alive-link"))));

        const auto broken = IntegrityChecker::findBrokenSymlinks(tmp.path(), 2);
        QCOMPARE(broken.size(), 1);
        QCOMPARE(broken.first().kind, QStringLiteral("symlink"));
        QCOMPARE(broken.first().path, tmp.filePath(QStringLiteral("dead-link")));

        const auto pkgIssues = IntegrityChecker::parsePacmanQkOutput(QStringLiteral(
            "foo: 42 total files, 0 missing files\n"
            "warning: bar: /usr/share/bar/missing.dat (No such file or directory)\n"
            "bar: 10 total files, 1 missing file\n"));
        QCOMPARE(pkgIssues.size(), 1);
        QCOMPARE(pkgIssues.first().packageName, QStringLiteral("bar"));
        QVERIFY(pkgIssues.first().details.contains(QLatin1String("missing.dat")));
    }

    void boostProfilesAndRollbackStateRoundTrip()
    {
        QStandardPaths::setTestModeEnabled(true);
        const auto profiles = BoostManager::availableProfiles(true);
        QCOMPARE(profiles.size(), 4);
        QCOMPARE(profiles.first().id, QStringLiteral("balanced"));

        BoostRollbackState state;
        state.active = true;
        state.activeProfileId = QStringLiteral("dev");
        state.activeProfileName = QStringLiteral("Development & Heavy Build");
        state.appliedAtIso = QStringLiteral("2026-11-23T00:00:00Z");
        state.previousPowerProfile = QStringLiteral("balanced");
        state.previousScxScheduler = QStringLiteral("bpfland");
        state.previousScxMode = QStringLiteral("auto");
        state.balooWasRunning = true;
        QVERIFY(BoostManager::saveRollbackState(state));

        const BoostRollbackState loaded = BoostManager::loadRollbackState();
        QVERIFY(loaded.active);
        QCOMPARE(loaded.activeProfileId, state.activeProfileId);
        QCOMPARE(loaded.previousPowerProfile, state.previousPowerProfile);
        QCOMPARE(loaded.previousScxScheduler, state.previousScxScheduler);
        QCOMPARE(loaded.balooWasRunning, true);

        BoostRollbackState cleared;
        cleared.active = false;
        QVERIFY(BoostManager::saveRollbackState(cleared));
        QVERIFY(!BoostManager::loadRollbackState().active);
    }

    void processProtectionAndMockTelemetryAreConsistent()
    {
        QVERIFY(ProcessMonitor::isProtectedProcessName(QStringLiteral("systemd")));
        QVERIFY(ProcessMonitor::isProtectedProcessName(QStringLiteral("kwin_wayland")));
        QVERIFY(ProcessMonitor::isProtectedProcessName(QStringLiteral("plasmashell")));
        QVERIFY(ProcessMonitor::isProtectedProcessName(QStringLiteral("ktune")));
        QVERIFY(!ProcessMonitor::isProtectedProcessName(QStringLiteral("firefox")));

        const auto snap = MockData::systemSnapshot();
        QVERIFY(!snap.hostname.isEmpty());
        QVERIFY(snap.memory.totalBytes > 0);
        QCOMPARE(snap.memory.activeAppBytes + snap.memory.cacheReclaimBytes + snap.memory.freeBytes,
                 snap.memory.totalBytes);
        QVERIFY(!snap.physicalDisks.isEmpty());
        QVERIFY(!snap.pciDevices.isEmpty());
        QVERIFY(!snap.usbDevices.isEmpty());
        QVERIFY(!MockData::processes().isEmpty());
        QVERIFY(!MockData::brokenEntries().isEmpty());
    }

    void fastSysProbeReadsDeepCpuDetailsAndOsHistoryWorks()
    {
        QStandardPaths::setTestModeEnabled(true);

        const auto fast = SysProbe::collectFast();
        QVERIFY(fast.cpuThreads > 0);
        QVERIFY(!fast.cpuModel.isEmpty());
        QVERIFY(fast.memory.totalBytes > 0);

        OsChangeEntry entry;
        entry.id = QStringLiteral("test_os_1");
        entry.timestampIso = QStringLiteral("2026-11-23T00:00:00");
        entry.kind = QStringLiteral("power_profile");
        entry.title = QStringLiteral("Power Profile test");
        entry.summary = QStringLiteral("balanced -> performance");
        entry.reverted = false;
        entry.rollbackPayload = QJsonObject{{QStringLiteral("prev"), QStringLiteral("balanced")}};

        OsHistoryManager::saveEntries({entry});
        const auto loaded = OsHistoryManager::loadEntries();
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().id, entry.id);
        QVERIFY(!loaded.first().reverted);
    }

    void pathGuardProtectsWhatMustStay()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString h = dir.path();
        const auto touch = [&h](const QString &rel, const QByteArray &data = "x") {
            QDir().mkpath(QFileInfo(h + QLatin1Char('/') + rel).absolutePath());
            QFile f(h + QLatin1Char('/') + rel);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(data);
        };
        touch(QStringLiteral(".ssh/id_ed25519"));
        touch(QStringLiteral("Projetos/app/.git/config"));
        touch(QStringLiteral("Projetos/app/src/main.cpp"));
        touch(QStringLiteral("Backups/kup/HEAD"));
        touch(QStringLiteral("Backups/kup/objects/pack/pack-1.pack"));
        QDir().mkpath(h + QStringLiteral("/Backups/kup/refs"));
        touch(QStringLiteral(".local/share/plasma-vault/Cofre.enc/gocryptfs.conf"));
        touch(QStringLiteral(".local/share/plasma-vault/Cofre.enc/abc/blob"));
        touch(QStringLiteral("Games/prefix/system.reg"));
        touch(QStringLiteral("Games/prefix/drive_c/game.exe"));
        touch(QStringLiteral("Downloads/movie.mkv"));
        touch(QStringLiteral("Downloads/open.iso"));
        touch(QStringLiteral(".local/share/Trash/files/old.txt"));
        touch(QStringLiteral(".thunderbird/profile/global-messages-db.sqlite"));

        PathGuard guard(h, false);
        guard.setOpenFilesForTest({{h + QStringLiteral("/Downloads/open.iso"), QStringLiteral("firefox")}});
        const auto risk = [&](const QString &rel) {
            return guard.classify(rel.startsWith(QLatin1Char('/')) ? rel : h + QLatin1Char('/') + rel).risk;
        };

        QCOMPARE(guard.classify(h).risk, PathRisk::Protected);
        QCOMPARE(risk(QStringLiteral(".local")), PathRisk::Protected);
        QCOMPARE(risk(QStringLiteral(".local/share")), PathRisk::Protected);
        QCOMPARE(risk(QStringLiteral("Projetos")), PathRisk::Protected);
        QCOMPARE(risk(QStringLiteral(".ssh/id_ed25519")), PathRisk::Protected);
        QCOMPARE(risk(QStringLiteral("Projetos/app/.git/config")), PathRisk::Protected);
        QCOMPARE(risk(QStringLiteral("Backups/kup/objects/pack/pack-1.pack")), PathRisk::Protected);
        QCOMPARE(risk(QStringLiteral(".local/share/plasma-vault/Cofre.enc/abc/blob")), PathRisk::Protected);
        QCOMPARE(risk(QStringLiteral(".local/share/Trash/files/old.txt")), PathRisk::Protected);
        QCOMPARE(risk(QStringLiteral("/usr/bin/ls")), PathRisk::Protected);
        const PathVerdict open = guard.classify(h + QStringLiteral("/Downloads/open.iso"));
        QCOMPARE(open.risk, PathRisk::Protected);
        QVERIFY(open.reason.contains(QStringLiteral("firefox")));
        QCOMPARE(risk(QStringLiteral("Downloads")), PathRisk::Protected); // a folder with an open file in it

        QCOMPARE(risk(QStringLiteral("Projetos/app/src/main.cpp")), PathRisk::Warn);
        QCOMPARE(risk(QStringLiteral("Games/prefix/drive_c/game.exe")), PathRisk::Warn);
        QCOMPARE(risk(QStringLiteral(".thunderbird/profile/global-messages-db.sqlite")), PathRisk::Warn);
        QCOMPARE(risk(QStringLiteral("Downloads/movie.mkv")), PathRisk::Ok);
    }

    void safePathChecksCompareWholeSegments()
    {
        const QString home = QDir::homePath();
        QVERIFY(CleanEngine::isSafeCleanPath(home + QStringLiteral("/.local/share/Trash/files/.gitignore"), home));
        QVERIFY(CleanEngine::isSafeCleanPath(home + QStringLiteral("/.local/share/Trash/files/.github"), home));
        QVERIFY(!CleanEngine::isSafeCleanPath(home + QStringLiteral("/Projetos/x/.git/objects"), home));
        QVERIFY(!CleanEngine::isSafeCleanPath(home + QStringLiteral("/.ssh/known_hosts"), home));
    }

    void trashIsSplitByDeletionDate()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString trash = dir.path() + QStringLiteral("/Trash");
        QDir().mkpath(trash + QStringLiteral("/files"));
        QDir().mkpath(trash + QStringLiteral("/info"));
        const QDateTime now = QDateTime::currentDateTime();
        const auto add = [&](const QString &name, const QDateTime &deleted, bool withInfo) {
            QFile f(trash + QStringLiteral("/files/") + name);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray(1000, 'a'));
            if (withInfo) {
                QFile info(trash + QStringLiteral("/info/") + name + QStringLiteral(".trashinfo"));
                QVERIFY(info.open(QIODevice::WriteOnly));
                info.write("[Trash Info]\nPath=/home/x/" + name.toUtf8() + "\nDeletionDate=" + deleted.toString(Qt::ISODate).toUtf8() + "\n");
            }
        };
        add(QStringLiteral("old.txt"), now.addDays(-60), true);
        add(QStringLiteral("recent.txt"), now.addDays(-2), true);
        add(QStringLiteral("noinfo.txt"), {}, false);
        QFile orphan(trash + QStringLiteral("/info/gone.txt.trashinfo"));
        QVERIFY(orphan.open(QIODevice::WriteOnly));
        orphan.close();

        const QList<CleanTarget> parts = CleanEngine::scanTrash(trash, 30, now);
        QCOMPARE(parts.size(), 2);
        const CleanTarget &oldT = parts.at(0);
        const CleanTarget &recentT = parts.at(1);
        QCOMPARE(oldT.id, QStringLiteral("trash_old"));
        QVERIFY(oldT.defaultSelected);
        QCOMPARE(oldT.itemCount, 2); // old.txt and the one without a date
        QVERIFY(oldT.paths.contains(trash + QStringLiteral("/info/gone.txt.trashinfo")));
        QCOMPARE(recentT.id, QStringLiteral("trash_recent"));
        QVERIFY(!recentT.defaultSelected);
        QCOMPARE(recentT.safety, SafetyLevel::Caution);
        QCOMPARE(recentT.itemCount, 1);
        QVERIFY(recentT.paths.contains(trash + QStringLiteral("/files/recent.txt")));
        QVERIFY(recentT.paths.contains(trash + QStringLiteral("/info/recent.txt.trashinfo")));
        QVERIFY(!oldT.paths.contains(trash + QStringLiteral("/files/recent.txt")));
    }

    void buildFoldersNeedAMatchingProject()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString r = dir.path();
        const auto touch = [&r](const QString &rel, int bytes = 2048) {
            QDir().mkpath(QFileInfo(r + QLatin1Char('/') + rel).absolutePath());
            QFile f(r + QLatin1Char('/') + rel);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray(bytes, 'b'));
        };
        touch(QStringLiteral("web/package.json"), 10);
        touch(QStringLiteral("web/node_modules/lib/index.js"));
        touch(QStringLiteral("notes/build/chapter1.md")); // a folder called build, but source
        touch(QStringLiteral("py/pyproject.toml"), 10);
        touch(QStringLiteral("py/.venv/pyvenv.cfg"), 10);
        touch(QStringLiteral("py/.venv/lib/site.py"));
        touch(QStringLiteral("cpp/CMakeLists.txt"), 10);
        touch(QStringLiteral("cpp/build/app.o"));

        QVERIFY(DiskScanner::parentMatchesArtifact(QStringLiteral("node_modules"), r + QStringLiteral("/web")));
        QVERIFY(!DiskScanner::parentMatchesArtifact(QStringLiteral("build"), r + QStringLiteral("/notes")));
        QVERIFY(!DiskScanner::parentMatchesArtifact(QStringLiteral("venv"), r + QStringLiteral("/py")));

        bool gitUsed = false;
        if (!QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty()) {
            // cpp/build is committed to Git: it is part of the project.
            gitUsed = QProcess::execute(QStringLiteral("git"), {QStringLiteral("-C"), r + QStringLiteral("/cpp"), QStringLiteral("init"), QStringLiteral("-q")}) == 0
                && QProcess::execute(QStringLiteral("git"), {QStringLiteral("-C"), r + QStringLiteral("/cpp"), QStringLiteral("add"), QStringLiteral("build/app.o")}) == 0;
        }

        const auto found = DiskScanner::scanInactiveDevArtifacts(r, 0, 1);
        QStringList paths;
        for (const DiskConsumer &dc : found) {
            paths << dc.path;
            if (dc.path.endsWith(QLatin1String("/.venv"))) {
                QCOMPARE(dc.kind, QStringLiteral("python-env"));
            }
        }
        QVERIFY(paths.contains(r + QStringLiteral("/web/node_modules")));
        QVERIFY(paths.contains(r + QStringLiteral("/py/.venv")));
        QVERIFY(!paths.contains(r + QStringLiteral("/notes/build")));
        if (gitUsed) {
            QVERIFY(!paths.contains(r + QStringLiteral("/cpp/build")));
        }
    }

    void junkIsRecognizedConservatively()
    {
        QCOMPARE(JunkScanner::junkKind(QStringLiteral("/h/Docs/.DS_Store"), 6000, 0, false), QStringLiteral("osjunk"));
        QCOMPARE(JunkScanner::junkKind(QStringLiteral("/h/Docs/__MACOSX"), 0, 0, true), QStringLiteral("osjunk"));
        QCOMPARE(JunkScanner::junkKind(QStringLiteral("/h/Downloads/video.mp4.part"), 9000, 5, false), QStringLiteral("partial"));
        QCOMPARE(JunkScanner::junkKind(QStringLiteral("/h/Downloads/video.mp4.part"), 9000, 1, false), QString()); // may still be downloading
        QCOMPARE(JunkScanner::junkKind(QStringLiteral("/h/src/notes.txt~"), 10, 3, false), QStringLiteral("editor"));
        QCOMPARE(JunkScanner::junkKind(QStringLiteral("/h/src/.main.cpp.swp"), 10, 3, false), QStringLiteral("editor"));
        QCOMPARE(JunkScanner::junkKind(QStringLiteral("/h/src/.main.cpp.swp"), 10, 0, false), QString()); // the editor may be open
        QCOMPARE(JunkScanner::junkKind(QStringLiteral("/h/app/hs_err_pid4242.log"), 10, 8, false), QStringLiteral("crash"));
        QCOMPARE(JunkScanner::junkKind(QStringLiteral("/h/app/hs_err_pid4242.log"), 10, 2, false), QString());
        QCOMPARE(JunkScanner::junkKind(QStringLiteral("/h/Docs/report.pdf"), 10, 400, false), QString());
        QCOMPARE(JunkScanner::junkKind(QStringLiteral("/h/Docs/build.gradle"), 10, 400, false), QString());

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile apple(dir.filePath(QStringLiteral("._photo.jpg")));
        QVERIFY(apple.open(QIODevice::WriteOnly));
        apple.write(QByteArray::fromHex("0005160700020000") + QByteArray(100, '\0'));
        apple.close();
        QFile real(dir.filePath(QStringLiteral("._config")));
        QVERIFY(real.open(QIODevice::WriteOnly));
        real.write("user settings");
        real.close();
        QCOMPARE(JunkScanner::junkKind(apple.fileName(), apple.size(), 0, false), QStringLiteral("osjunk"));
        QCOMPARE(JunkScanner::junkKind(real.fileName(), real.size(), 0, false), QString());
    }

    void leftoversAreOnlyFoldersOfMissingPrograms()
    {
        InstalledIndex idx;
        for (const char *n : {"firefox", "org.kde.kate", "jetbrains-toolbox", "akonadi", "neovim", "Visual Studio Code", "code"}) {
            idx.add(QString::fromLatin1(n));
        }
        idx.finish();
        QVERIFY(JunkScanner::looksInstalled(QStringLiteral("firefox"), idx));
        QVERIFY(JunkScanner::looksInstalled(QStringLiteral("kate"), idx));
        QVERIFY(JunkScanner::looksInstalled(QStringLiteral("JetBrains"), idx));
        QVERIFY(JunkScanner::looksInstalled(QStringLiteral("phishingurl"), idx)); // KMail's, under another name
        QVERIFY(JunkScanner::looksInstalled(QStringLiteral("github-copilot"), idx)); // neovim can use it
        QVERIFY(JunkScanner::looksInstalled(QStringLiteral("autostart"), idx));
        QVERIFY(JunkScanner::looksInstalled(QStringLiteral("kdeconnect"), idx));
        QVERIFY(JunkScanner::looksInstalled(QStringLiteral("Code"), idx));
        QVERIFY(!JunkScanner::looksInstalled(QStringLiteral("wesnoth"), idx));
        QVERIFY(!JunkScanner::looksInstalled(QStringLiteral(".llamafile"), idx));
        QVERIFY(!JunkScanner::looksInstalled(QStringLiteral("com.spotify.Client"), idx));
    }

    void duplicateKeeperPrefersTheOriginal()
    {
        const QString h = QStringLiteral("/home/u");
        const QStringList ordered = DiskScanner::orderDuplicateCopies(
            {h + QStringLiteral("/Downloads/foto (1).jpg"), h + QStringLiteral("/Imagens/Férias/foto.jpg"), h + QStringLiteral("/Imagens/Férias/foto - cópia.jpg")}, h);
        QCOMPARE(ordered.first(), h + QStringLiteral("/Imagens/Férias/foto.jpg"));
        QCOMPARE(ordered.last(), h + QStringLiteral("/Downloads/foto (1).jpg"));
        QVERIFY(DiskScanner::duplicateKeepScore(h + QStringLiteral("/Documentos/a.pdf"), h)
                < DiskScanner::duplicateKeepScore(h + QStringLiteral("/Documentos/a.bak"), h));
    }

    void processSamplesParseTheStatLine()
    {
        // Field 2 (the name) may hold spaces and parentheses.
        const QByteArray line = "4242 (Web Content (x)) S 1 4242 4242 0 -1 4194560 100 0 0 0 350 150 0 0 20 0 27 0 98765 0 0";
        ProcessSampler::StatFields st;
        QVERIFY(ProcessSampler::parseStatLine(line, &st));
        QCOMPARE(st.comm, QStringLiteral("Web Content (x)"));
        QCOMPARE(st.state, QStringLiteral("S"));
        QCOMPARE(st.utime, quint64(350));
        QCOMPARE(st.stime, quint64(150));
        QCOMPARE(st.threads, 27);
        QCOMPARE(st.starttime, quint64(98765));
        QVERIFY(!ProcessSampler::parseStatLine("garbage", &st));
        // 200 ticks in 2 s on a 4-core machine at 100 ticks/s: a quarter of the machine
        QCOMPARE(ProcessSampler::cpuShare(200, 2.0, 100, 4), 25.0);
        QCOMPARE(ProcessSampler::cpuShare(10, 0.0, 100, 4), 0.0);

        ProcessSampler sampler;
        ProcessTotals totals;
        const auto list = sampler.sample(&totals);
        QVERIFY(!list.isEmpty());
        QVERIFY(totals.memTotalBytes > 0);
        QVERIFY(totals.cpuCount >= 1);
        const bool sawSelf = std::any_of(list.cbegin(), list.cend(), [](const ProcessEntry &p) { return p.pid == QCoreApplication::applicationPid(); });
        QVERIFY(sawSelf);
    }

    void dryRunChangesNothing()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QByteArray oldHome = qgetenv("HOME");
        qputenv("HOME", QFile::encodeName(dir.path()));
        const QString h = QDir::homePath();
        QCOMPARE(h, dir.path());
        QDir().mkpath(h + QStringLiteral("/.cache/thumbnails/large"));
        QDir().mkpath(h + QStringLiteral("/Docs"));
        for (const QString &rel : {QStringLiteral("/.cache/thumbnails/large/a.png"), QStringLiteral("/Docs/movie.part")}) {
            QFile f(h + rel);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray(5000, 'c'));
        }
        CleanTarget cache;
        cache.id = QStringLiteral("thumbs");
        cache.paths = {h + QStringLiteral("/.cache/thumbnails")};
        CleanTarget junk;
        junk.id = QStringLiteral("junk_partial");
        junk.useTrash = true;
        junk.removeEntries = true;
        junk.paths = {h + QStringLiteral("/Docs/movie.part")};

        const CleanResult res = CleanEngine::execute({cache, junk}, {QStringLiteral("thumbs"), QStringLiteral("junk_partial")}, true, true);
        qputenv("HOME", oldHome);

        QVERIFY(res.dryRun);
        QVERIFY2(res.ok, qPrintable(res.errors.join(QLatin1Char('\n'))));
        QCOMPARE(res.freedBytes, qint64(5000));
        QCOMPARE(res.movedToTrash, 1);
        QCOMPARE(res.trashedBytes, qint64(5000));
        QVERIFY(res.manifestPath.isEmpty());
        QVERIFY(res.snapshotCreated.isEmpty());
        QVERIFY(QFile::exists(dir.path() + QStringLiteral("/.cache/thumbnails/large/a.png")));
        QVERIFY(QFile::exists(dir.path() + QStringLiteral("/Docs/movie.part")));
        QVERIFY(!QDir(dir.path() + QStringLiteral("/.local/share/Trash")).exists());
    }
};

QTEST_GUILESS_MAIN(CoreTest)
#include "coretest.moc"
