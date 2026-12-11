// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "servicemanager.h"
#include "privilegeexec.h"

#include <KLazyLocalizedString>
#include <KLocalizedString>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>

#include <algorithm>

#include <unistd.h>

namespace KTune
{

namespace
{

QString runQuick(const QString &exe, const QStringList &args, int timeoutMs = 2500, int *exitCode = nullptr)
{
    if (QStandardPaths::findExecutable(exe).isEmpty()) {
        if (exitCode) {
            *exitCode = -1;
        }
        return {};
    }
    QProcess p;
    // Output is parsed: force untranslated messages.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    p.setProcessEnvironment(env);
    p.start(exe, args);
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(200);
        if (exitCode) {
            *exitCode = -2;
        }
        return {};
    }
    if (exitCode) {
        *exitCode = p.exitCode();
    }
    return QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError()).trimmed();
}

QList<QPair<QString, qint64>> sampleProcRssSnapshot()
{
    QList<QPair<QString, qint64>> list;
    const QDir proc(QStringLiteral("/proc"));
    const long sysPage = ::sysconf(_SC_PAGESIZE);
    const long pageSz = sysPage > 0 ? sysPage : 4096;
    for (const QString &pidStr : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool okPid = false;
        const int pid = pidStr.toInt(&okPid);
        if (!okPid || pid <= 0) {
            continue;
        }
        const QString base = QStringLiteral("/proc/") + pidStr;
        QFile fc(base + QStringLiteral("/comm"));
        if (!fc.open(QIODevice::ReadOnly)) {
            continue;
        }
        QString label = QString::fromUtf8(fc.readAll()).trimmed();
        QFile fcmd(base + QStringLiteral("/cmdline"));
        if (fcmd.open(QIODevice::ReadOnly)) {
            QByteArray raw = fcmd.read(512);
            raw.replace('\0', ' ');
            const QString c = QString::fromUtf8(raw).trimmed();
            if (!c.isEmpty()) {
                label += QLatin1Char(' ') + c;
            }
        }
        qint64 rssBytes = 0;
        QFile fm(base + QStringLiteral("/statm"));
        if (fm.open(QIODevice::ReadOnly)) {
            const QByteArrayList cols = fm.readAll().trimmed().split(' ');
            if (cols.size() >= 2) {
                rssBytes = cols.at(1).toLongLong() * pageSz;
            }
        }
        if (rssBytes > 0) {
            list.append({label, rssBytes});
        }
    }
    return list;
}

qint64 rssBytesForProcessMatch(const QString &execLine, const QList<QPair<QString, qint64>> &procSnapshot)
{
    if (execLine.isEmpty()) {
        return 0;
    }
    const QString bin = QFileInfo(execLine.split(QLatin1Char(' '), Qt::SkipEmptyParts).value(0)).fileName();
    if (bin.size() < 3) {
        return 0;
    }
    qint64 totalBytes = 0;
    for (const auto &[label, rss] : procSnapshot) {
        if (label.contains(bin, Qt::CaseInsensitive)) {
            totalBytes += rss;
        }
    }
    return totalBytes;
}

bool validateUnitName(const QString &unit)
{
    static const QRegularExpression re(QStringLiteral("^[a-zA-Z0-9_.@][a-zA-Z0-9_.@-]*$")); // no leading dash
    return !unit.isEmpty() && re.match(unit).hasMatch();
}

} // namespace

StartupItem ServiceManager::parseDesktopEntry(const QString &content, const QString &filePath)
{
    StartupItem item;
    item.sourceKind = QStringLiteral("autostart");
    item.filePath = filePath;
    item.id = QStringLiteral("autostart:") + QFileInfo(filePath).fileName();
    item.name = QFileInfo(filePath).completeBaseName();
    item.iconName = QStringLiteral("application-x-executable");
    item.enabled = true;

    bool inDesktopGroup = false;
    bool hidden = false;
    bool gnomeEnabled = true;

    for (const QString &rawLine : content.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (line.startsWith(QLatin1Char('['))) {
            inDesktopGroup = (line == QLatin1String("[Desktop Entry]"));
            continue;
        }
        if (!inDesktopGroup) {
            continue;
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) {
            continue;
        }
        const QString key = line.left(eq).trimmed();
        const QString val = line.mid(eq + 1).trimmed();
        if (key == QLatin1String("Name")) {
            item.name = val;
        } else if (key == QLatin1String("Comment")) {
            item.description = val;
        } else if (key == QLatin1String("Exec")) {
            item.exec = val;
        } else if (key == QLatin1String("Icon")) {
            item.iconName = val;
        } else if (key == QLatin1String("Hidden")) {
            hidden = (val.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0);
        } else if (key == QLatin1String("X-GNOME-Autostart-enabled")) {
            gnomeEnabled = (val.compare(QLatin1String("false"), Qt::CaseInsensitive) != 0);
        }
    }

    item.enabled = !hidden && gnomeEnabled;
    return item;
}

QString ServiceManager::toggleDesktopHiddenIni(const QString &desktopContent, bool enabled)
{
    QStringList lines = desktopContent.split(QLatin1Char('\n'));
    const QString targetVal = enabled ? QStringLiteral("false") : QStringLiteral("true");
    bool inDesktopGroup = false;
    bool foundHidden = false;
    bool foundGnome = false;
    int insertIdx = -1;

    for (int i = 0; i < lines.size(); ++i) {
        const QString trimmed = lines.at(i).trimmed();
        if (trimmed.startsWith(QLatin1Char('['))) {
            if (inDesktopGroup && insertIdx < 0) {
                insertIdx = i;
            }
            inDesktopGroup = (trimmed == QLatin1String("[Desktop Entry]"));
            continue;
        }
        if (!inDesktopGroup) {
            continue;
        }
        if (trimmed.startsWith(QLatin1String("Hidden="))) {
            lines[i] = QStringLiteral("Hidden=") + targetVal;
            foundHidden = true;
        } else if (trimmed.startsWith(QLatin1String("X-GNOME-Autostart-enabled="))) {
            lines[i] = QStringLiteral("X-GNOME-Autostart-enabled=") + (enabled ? QStringLiteral("true") : QStringLiteral("false"));
            foundGnome = true;
        }
    }

    if (!foundHidden) {
        const QString newLine = QStringLiteral("Hidden=") + targetVal;
        if (insertIdx >= 0) {
            lines.insert(insertIdx, newLine);
        } else {
            lines.append(newLine);
        }
    }
    if (!enabled && !foundGnome) {
        if (insertIdx >= 0) {
            lines.insert(insertIdx, QStringLiteral("X-GNOME-Autostart-enabled=false"));
        } else {
            lines.append(QStringLiteral("X-GNOME-Autostart-enabled=false"));
        }
    }
    return lines.join(QLatin1Char('\n'));
}

QList<StartupItem> ServiceManager::listAll(const QList<BootBlameEntry> &blameList)
{
    QList<StartupItem> out;
    QHash<QString, int> blameMap;
    for (const BootBlameEntry &b : blameList) {
        blameMap.insert(b.unit, b.durationMs);
    }

    const auto procSnap = sampleProcRssSnapshot();
    // 1) User Autostart (~/.config/autostart/*.desktop)
    const QString autoDirPath = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/autostart");
    const QDir autoDir(autoDirPath);
    if (autoDir.exists()) {
        for (const QFileInfo &fi : autoDir.entryInfoList({QStringLiteral("*.desktop")}, QDir::Files | QDir::NoDotAndDotDot)) {
            QFile f(fi.absoluteFilePath());
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                continue;
            }
            StartupItem item = parseDesktopEntry(QString::fromUtf8(f.readAll()), fi.absoluteFilePath());
            if (item.exec.isEmpty()) {
                item.exec = item.name;
            }
            item.memoryBytes = item.enabled ? rssBytesForProcessMatch(item.exec, procSnap) : 0;
            item.active = item.memoryBytes > 0;
            out.append(item);
        }
    }

    // 2) Curated notable system services queried in a single batched systemctl call
    struct SysUnitDesc {
        const char *unit;
        KLazyLocalizedString title;
        KLazyLocalizedString desc;
        bool essentialWarn;
    };
    static const SysUnitDesc kSysUnits[] = {
        {"NetworkManager-wait-online.service", kli18nc("service", "Wait for the network at boot"), kli18nc("service", "Holds the boot until the network is connected."), false},
        {"ollama.service", kli18nc("service", "Ollama (local AI)"), kli18nc("service", "Runs AI models on this computer."), false},
        {"mariadb.service", kli18nc("service", "MariaDB (database)"), kli18nc("service", "Only needed if you develop or use programs that depend on it."), false},
        {"docker.service", kli18nc("service", "Docker (containers)"), kli18nc("service", "Only needed at boot if your containers must start by themselves."), false},
        {"bluetooth.service", kli18nc("service", "Bluetooth"), kli18nc("service", "Headphones, mice, keyboards and other Bluetooth devices."), false},
        {"cups.service", kli18nc("service", "Printing (CUPS)"), kli18nc("service", "Local and network printers."), false},
        {"avahi-daemon.service", kli18nc("service", "Network discovery (Avahi)"), kli18nc("service", "Finds printers and other devices on the local network."), false},
        {"sshd.service", kli18nc("service", "Remote access (SSH)"), kli18nc("service", "Lets other computers log in to this one."), false},
        {"earlyoom.service", kli18nc("service", "Protection against freezes (earlyoom)"), kli18nc("service", "Closes the heaviest program before memory runs out."), false},
        {"scx_loader.service", kli18nc("service", "CPU scheduler loader (sched_ext)"), kli18nc("service", "Starts the CPU scheduler chosen in Performance."), false},
        {"warsaw.service", kli18nc("service", "Warsaw (bank security)"), kli18nc("service", "Required by some Brazilian banks in the browser."), true},
    };

    QStringList queryArgs{QStringLiteral("show"), QStringLiteral("--property=Id,LoadState,UnitFileState,ActiveState,MemoryCurrent")};
    for (const auto &u : kSysUnits) {
        queryArgs << QString::fromLatin1(u.unit);
    }
    const QString batchShow = runQuick(QStringLiteral("systemctl"), queryArgs, 3500);
    struct UnitState {
        QString loadState;
        QString unitFileState;
        QString activeState;
        qint64 memBytes = 0;
    };
    QHash<QString, UnitState> stateMap;
    for (const QString &block : batchShow.split(QStringLiteral("\n\n"), Qt::SkipEmptyParts)) {
        QString id;
        UnitState st;
        for (const QString &line : block.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0) {
                continue;
            }
            const QString k = line.left(eq);
            const QString v = line.mid(eq + 1).trimmed();
            if (k == QLatin1String("Id")) {
                id = v;
            } else if (k == QLatin1String("LoadState")) {
                st.loadState = v;
            } else if (k == QLatin1String("UnitFileState")) {
                st.unitFileState = v;
            } else if (k == QLatin1String("ActiveState")) {
                st.activeState = v;
            } else if (k == QLatin1String("MemoryCurrent")) {
                bool okM = false;
                const qint64 mv = v.toLongLong(&okM);
                if (okM && mv > 0 && mv < (1LL << 50)) {
                    st.memBytes = mv;
                }
            }
        }
        if (!id.isEmpty()) {
            stateMap.insert(id, st);
        }
    }

    for (const auto &u : kSysUnits) {
        const QString unitName = QString::fromLatin1(u.unit);
        const UnitState st = stateMap.value(unitName);
        if (st.loadState.isEmpty() || st.loadState == QLatin1String("not-found")) {
            continue;
        }
        StartupItem item;
        item.id = QStringLiteral("sys:") + unitName;
        item.sourceKind = QStringLiteral("system-unit");
        item.filePath = unitName;
        item.name = KLocalizedString(u.title).toString();
        item.description = KLocalizedString(u.desc).toString();
        item.iconName = QStringLiteral("system-run");
        item.requiresRoot = true;
        item.essentialWarning = u.essentialWarn;
        item.enabled = (st.unitFileState == QLatin1String("enabled") || st.unitFileState == QLatin1String("enabled-runtime"));
        item.active = (st.activeState == QLatin1String("active"));
        item.memoryBytes = st.memBytes;
        item.bootImpactMs = blameMap.value(unitName, 0);
        out.append(item);
    }

    // 3) User systemd units & timers (relevant background helpers via single list-units query)
    const QString userUnits = runQuick(QStringLiteral("systemctl"),
                                       {QStringLiteral("--user"), QStringLiteral("list-unit-files"), QStringLiteral("--type=service,timer"), QStringLiteral("--no-legend")});
    const QString userActive = runQuick(QStringLiteral("systemctl"),
                                        {QStringLiteral("--user"), QStringLiteral("list-units"), QStringLiteral("--type=service,timer"), QStringLiteral("--state=active"), QStringLiteral("--no-legend")});
    QSet<QString> activeUserSet;
    for (const QString &l : userActive.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QString u = l.trimmed().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts).value(0);
        if (!u.isEmpty()) {
            activeUserSet.insert(u);
        }
    }
    for (const QString &line : userUnits.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList cols = line.trimmed().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (cols.size() < 2) {
            continue;
        }
        const QString unit = cols.at(0);
        const QString state = cols.at(1);
        if (unit.contains(QLatin1Char('@')) || state == QLatin1String("static") || state == QLatin1String("indirect")) {
            continue;
        }
        if (!(unit.contains(QLatin1String("appimage"), Qt::CaseInsensitive)
              || unit.contains(QLatin1String("arch-update"), Qt::CaseInsensitive)
              || unit.contains(QLatin1String("speech"), Qt::CaseInsensitive)
              || unit.contains(QLatin1String("ktune"), Qt::CaseInsensitive))) {
            continue;
        }
        StartupItem item;
        item.id = QStringLiteral("user:") + unit;
        item.sourceKind = QStringLiteral("user-unit");
        item.filePath = unit;
        item.name = unit;
        item.description = i18nc("user systemd unit", "Runs in the background for your user");
        item.iconName = QStringLiteral("preferences-system-services");
        item.enabled = (state == QLatin1String("enabled"));
        item.active = activeUserSet.contains(unit);
        out.append(item);
    }

    std::sort(out.begin(), out.end(), [](const StartupItem &a, const StartupItem &b) {
        if (a.sourceKind != b.sourceKind) {
            return a.sourceKind < b.sourceKind;
        }
        if (a.memoryBytes != b.memoryBytes) {
            return a.memoryBytes > b.memoryBytes;
        }
        return a.name.toLower() < b.name.toLower();
    });
    return out;
}

bool ServiceManager::setAutostartEnabled(const QString &desktopFilePath, bool enabled, QString *errorOut)
{
    // Só mexe em entradas de autostart do próprio usuário (~/.config/autostart/*.desktop),
    // nunca num caminho arbitrário que pudesse ser passado indevidamente.
    const QString autoDir = QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/autostart"));
    const QString cleanPath = QDir::cleanPath(desktopFilePath);
    if (!cleanPath.endsWith(QStringLiteral(".desktop")) || !cleanPath.startsWith(autoDir + QLatin1Char('/'))) {
        if (errorOut) {
            *errorOut = i18nc("error", "Invalid startup file location: %1", desktopFilePath);
        }
        return false;
    }
    QFile f(desktopFilePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = i18nc("error", "Could not read the startup file: %1", desktopFilePath);
        }
        return false;
    }
    const QString updated = toggleDesktopHiddenIni(QString::fromUtf8(f.readAll()), enabled);
    f.close();
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = i18nc("error", "Could not change the startup file: %1", desktopFilePath);
        }
        return false;
    }
    f.write(updated.toUtf8());
    return true;
}

bool ServiceManager::setUserUnitState(const QString &unitName, bool enabled, bool startNow, QString *errorOut)
{
    if (!validateUnitName(unitName)) {
        if (errorOut) {
            *errorOut = i18nc("error", "Invalid service name: %1", unitName);
        }
        return false;
    }
    int rc = 0;
    const QString verb = enabled ? QStringLiteral("enable") : QStringLiteral("disable");
    QStringList args{QStringLiteral("--user"), verb};
    if (startNow) {
        args << QStringLiteral("--now");
    }
    args << QStringLiteral("--") << unitName;
    const QString out = runQuick(QStringLiteral("systemctl"), args, 5000, &rc);
    if (rc != 0 && errorOut) {
        *errorOut = out;
    }
    return rc == 0;
}

bool ServiceManager::setSystemUnitState(const QString &unitName, bool enabled, bool startNow, QString *errorOut)
{
    if (!validateUnitName(unitName)) {
        if (errorOut) {
            *errorOut = i18nc("error", "Invalid service name: %1", unitName);
        }
        return false;
    }
    const QString verb = enabled ? QStringLiteral("enable") : QStringLiteral("disable");
    QStringList args{verb};
    if (startNow) {
        args << QStringLiteral("--now");
    }
    args << QStringLiteral("--") << unitName;
    const PrivilegedResult pr = PrivilegeExec::runCommand(QStringLiteral("systemctl"), args,
                                                          i18nc("sudo", "Change the system service %1", unitName), 60000);
    if (!pr.ok && errorOut) {
        *errorOut = pr.output;
    }
    return pr.ok;
}

bool ServiceManager::restoreSystemUnitState(const QString &unitName, bool enabled, bool active, QString *errorOut)
{
    // Restores both the boot state and the running state exactly, in one
    // authorization (enable/disable alone can't express "disabled but running").
    if (!validateUnitName(unitName)) {
        if (errorOut) {
            *errorOut = i18nc("error", "Invalid service name: %1", unitName);
        }
        return false;
    }
    const QString script = QStringLiteral("systemctl %1 -- '%3'\nsystemctl %2 -- '%3'\n")
                               .arg(enabled ? QStringLiteral("enable") : QStringLiteral("disable"),
                                    active ? QStringLiteral("start") : QStringLiteral("stop"),
                                    unitName);
    const PrivilegedResult pr = PrivilegeExec::runRootScript(script, i18nc("sudo", "Restore system service %1", unitName), 60000);
    if (!pr.ok && errorOut) {
        *errorOut = pr.output;
    }
    return pr.ok;
}

} // namespace KTune
