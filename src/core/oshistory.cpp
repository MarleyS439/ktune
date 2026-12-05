// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "oshistory.h"
#include "netprobe.h"
#include "privilegeexec.h"
#include "servicemanager.h"

#include <KLocalizedString>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QProcess>
#include <QRecursiveMutex>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>

namespace KTune
{

namespace
{

// QProcess::execute() waits forever; a hung systemctl/balooctl6 would
// freeze the caller. Returns the exit code, or -1 on timeout/failure.
int runBounded(const QString &program, const QStringList &args, int timeoutMs = 15000)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(500);
        return -1;
    }
    return p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
}


QString historyFilePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/ktune/os_history.json");
}

QString readFileStr(const QString &path, bool *existsOut = nullptr)
{
    QFileInfo fi(path);
    if (existsOut) {
        *existsOut = fi.exists();
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(f.readAll());
}

bool writeFileStr(const QString &path, const QString &content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }
    return f.write(content.toUtf8()) >= 0;
}

ActionOutcome runPkexecScript(const QString &script)
{
    const PrivilegedResult pr = PrivilegeExec::runRootScript(script, i18nc("sudo", "Change or restore a system setting"), 60000);
    return {pr.ok, pr.cancelled, pr.output.isEmpty() ? (pr.ok ? i18nc("status", "Applied successfully.") : i18nc("status", "The command failed without saying why.")) : pr.output};
}

QString runSimple(const QString &exe, const QStringList &args, int *rcOut = nullptr)
{
    QProcess p;
    p.start(exe, args);
    if (!p.waitForFinished(10000)) {
        p.kill();
        if (rcOut) {
            *rcOut = -1;
        }
        return {};
    }
    if (rcOut) {
        *rcOut = p.exitCode();
    }
    return QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError()).trimmed();
}

QString toBase64(const QString &text)
{
    return QString::fromLatin1(text.toUtf8().toBase64());
}

QString newId(const QString &kind)
{
    return kind + QLatin1Char('_') + QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMddhhmmsszzz"))
        + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::Id128).left(6);
}

QString powerProfileName(const QString &id)
{
    return Optimizer::powerProfileLabel(id);
}

QString schedulerName(const QString &id)
{
    return id.isEmpty() || id == QLatin1String("none") ? i18nc("scx", "kernel default") : QStringLiteral("scx_") + id.toLower();
}

QString restoreRootFileCmd(const QString &path, bool existed, const QString &content)
{
    QString clean = path;
    clean.remove(QLatin1Char('\''));
    if (!existed) {
        return QStringLiteral("rm -f '%1'\n").arg(clean);
    }
    return QStringLiteral("mkdir -p \"$(dirname '%1')\" && printf '%2' | base64 -d > '%1'\n").arg(clean, toBase64(content));
}

ActionOutcome executeRevert(const OsChangeEntry &e)
{
    const QJsonObject pl = e.rollbackPayload;
    if (e.kind == QLatin1String("power_profile")) {
        const QString prev = pl.value(QStringLiteral("prev")).toString(QStringLiteral("balanced"));
        return Optimizer::setPowerProfile(prev);
    }
    if (e.kind == QLatin1String("scx")) {
        const QString prevSched = pl.value(QStringLiteral("prevSched")).toString(QStringLiteral("none"));
        const QString prevMode = pl.value(QStringLiteral("prevMode")).toString(QStringLiteral("auto"));
        const bool hadToml = pl.value(QStringLiteral("hadToml")).toBool();
        const QString toml = pl.value(QStringLiteral("tomlContent")).toString();
        // The history file is user-writable: never splice its values into a
        // root script unchecked.
        static const QRegularExpression safeName(QStringLiteral("^[A-Za-z0-9_]{1,32}$"));
        if (!safeName.match(prevSched).hasMatch() || !safeName.match(prevMode).hasMatch()) {
            return {false, false, i18nc("rollback", "Could not undo: the saved scheduler settings are invalid.")};
        }
        QString script;
        if (hadToml) {
            script += restoreRootFileCmd(QStringLiteral("/etc/scx_loader.toml"), true, toml);
        }
        if (prevSched.isEmpty() || prevSched == QLatin1String("none")) {
            script += QStringLiteral("scxctl stop || true\n");
        } else {
            script += QStringLiteral("scxctl switch -s %1 -m %2 || scxctl start -s %1 -m %2\n").arg(prevSched, prevMode);
        }
        return runPkexecScript(script);
    }
    if (e.kind == QLatin1String("earlyoom")) {
        const bool prevEnabled = pl.value(QStringLiteral("prevEnabled")).toBool();
        const bool prevActive = pl.value(QStringLiteral("prevActive")).toBool();
        const bool hadCfg = pl.value(QStringLiteral("hadCfg")).toBool();
        const QString cfg = pl.value(QStringLiteral("cfgContent")).toString();
        QString script = restoreRootFileCmd(QStringLiteral("/etc/default/earlyoom"), hadCfg, cfg);
        script += prevEnabled ? QStringLiteral("systemctl enable earlyoom.service || true\n")
                              : QStringLiteral("systemctl disable earlyoom.service || true\n");
        script += prevActive ? QStringLiteral("systemctl restart earlyoom.service || true\n")
                             : QStringLiteral("systemctl stop earlyoom.service || true\n");
        return runPkexecScript(script);
    }
    if (e.kind == QLatin1String("wait_online")) {
        const bool prevEnabled = pl.value(QStringLiteral("prevEnabled")).toBool();
        return Optimizer::setWaitOnlineEnabled(prevEnabled);
    }
    if (e.kind == QLatin1String("wifi_powersave")) {
        const bool hadConf = pl.value(QStringLiteral("hadConf")).toBool();
        const QString conf = pl.value(QStringLiteral("confContent")).toString();
        QString script = restoreRootFileCmd(QStringLiteral("/etc/NetworkManager/conf.d/wifi-powersave-off.conf"), hadConf, conf);
        script += QStringLiteral("systemctl reload NetworkManager || true\n");
        // Put the radio back in the state the restored config implies, right away.
        script += QStringLiteral("for dev in $(iw dev 2>/dev/null | awk '/Interface/{print $2}'); do iw dev \"$dev\" set power_save %1 || true; done\n")
                      .arg(hadConf ? QStringLiteral("off") : QStringLiteral("on"));
        return runPkexecScript(script);
    }
    if (e.kind == QLatin1String("vaapi")) {
        const QString envPath = pl.value(QStringLiteral("envPath")).toString();
        const bool hadEnv = pl.value(QStringLiteral("hadEnv")).toBool();
        const QString envContent = pl.value(QStringLiteral("envContent")).toString();
        const QString chromPath = pl.value(QStringLiteral("chromPath")).toString();
        const bool hadChrom = pl.value(QStringLiteral("hadChrom")).toBool();
        const QString chromContent = pl.value(QStringLiteral("chromContent")).toString();

        if (!envPath.isEmpty()) {
            if (hadEnv) {
                writeFileStr(envPath, envContent);
            } else {
                QFile::remove(envPath);
            }
        }
        if (!chromPath.isEmpty()) {
            if (hadChrom) {
                writeFileStr(chromPath, chromContent);
            } else {
                QFile::remove(chromPath);
            }
        }
        const QJsonArray ffArr = pl.value(QStringLiteral("firefoxFiles")).toArray();
        for (const QJsonValue &v : ffArr) {
            const QJsonObject fo = v.toObject();
            const QString fp = fo.value(QStringLiteral("path")).toString();
            if (fo.value(QStringLiteral("existed")).toBool()) {
                writeFileStr(fp, fo.value(QStringLiteral("content")).toString());
            } else {
                QFile::remove(fp);
            }
        }
        // Restore the session variable the saved file had (if any), never a guessed driver.
        static const QRegularExpression reDrv(QStringLiteral("^LIBVA_DRIVER_NAME=([A-Za-z0-9_]+)\\s*$"), QRegularExpression::MultilineOption);
        const auto mDrv = reDrv.match(envContent);
        const QStringList envArgs = (hadEnv && mDrv.hasMatch())
            ? QStringList{QStringLiteral("--user"), QStringLiteral("set-environment"), QStringLiteral("LIBVA_DRIVER_NAME=") + mDrv.captured(1)}
            : QStringList{QStringLiteral("--user"), QStringLiteral("unset-environment"), QStringLiteral("LIBVA_DRIVER_NAME")};
        QProcess envProc;
        envProc.start(QStringLiteral("systemctl"), envArgs);
        if (!envProc.waitForFinished(5000)) {
            envProc.kill();
        }
        return {true, false, i18nc("vaapi", "The previous video settings were restored. Restart the browser to apply.")};
    }
    if (e.kind == QLatin1String("baloo")) {
        const QString path = pl.value(QStringLiteral("path")).toString();
        const bool existed = pl.value(QStringLiteral("existed")).toBool();
        const QString content = pl.value(QStringLiteral("content")).toString();
        if (existed) {
            writeFileStr(path, content);
        } else {
            QFile::remove(path);
        }
        runBounded(QStringLiteral("balooctl6"), {QStringLiteral("restart")});
        return {true, false, i18nc("baloo", "The previous file search settings were restored.")};
    }
    if (e.kind == QLatin1String("wifi_dns")) {
        const QString prof = pl.value(QStringLiteral("profile")).toString();
        const QString ipv4Dns = pl.value(QStringLiteral("ipv4Dns")).toString();
        const QString ipv6Dns = pl.value(QStringLiteral("ipv6Dns")).toString();
        const QString ignoreAuto4 = pl.value(QStringLiteral("ignoreAuto4")).toString(QStringLiteral("no"));
        const QString ignoreAuto6 = pl.value(QStringLiteral("ignoreAuto6")).toString(QStringLiteral("no"));
        const QString dotMode = pl.value(QStringLiteral("dotMode")).toString(QStringLiteral("-1"));
        int rc = 0;
        const QString out = runSimple(QStringLiteral("nmcli"),
                                      {QStringLiteral("connection"), QStringLiteral("modify"), prof,
                                       QStringLiteral("ipv4.dns"), ipv4Dns,
                                       QStringLiteral("ipv6.dns"), ipv6Dns,
                                       QStringLiteral("ipv4.ignore-auto-dns"), ignoreAuto4,
                                       QStringLiteral("ipv6.ignore-auto-dns"), ignoreAuto6,
                                       QStringLiteral("connection.dns-over-tls"), dotMode},
                                      &rc);
        return {rc == 0, false, rc == 0 ? i18nc("net", "Restored previous DNS settings on %1.", prof) : out};
    }
    if (e.kind == QLatin1String("startup_autostart")) {
        const QString path = pl.value(QStringLiteral("path")).toString();
        const QString content = pl.value(QStringLiteral("content")).toString();
        if (!writeFileStr(path, content)) {
            return {false, false, i18nc("error", "Could not restore %1", path)};
        }
        return {true, false, i18nc("startup", "%1 is back to how it was.", QFileInfo(path).fileName())};
    }
    if (e.kind == QLatin1String("startup_user_unit")) {
        const QString unit = pl.value(QStringLiteral("unit")).toString();
        const bool prevEnabled = pl.value(QStringLiteral("prevEnabled")).toBool();
        const bool prevActive = pl.value(QStringLiteral("prevActive")).toBool();
        QString err;
        const bool ok = ServiceManager::setUserUnitState(unit, prevEnabled, prevEnabled == prevActive, &err);
        if (ok && prevEnabled != prevActive) {
            runSimple(QStringLiteral("systemctl"), {QStringLiteral("--user"), prevActive ? QStringLiteral("start") : QStringLiteral("stop"), unit});
        }
        return {ok, false, ok ? i18nc("startup", "%1 is back to how it was.", unit) : err};
    }
    if (e.kind == QLatin1String("startup_system_unit")) {
        const QString unit = pl.value(QStringLiteral("unit")).toString();
        const bool prevEnabled = pl.value(QStringLiteral("prevEnabled")).toBool();
        const bool prevActive = pl.value(QStringLiteral("prevActive")).toBool();
        QString err;
        const bool ok = ServiceManager::restoreSystemUnitState(unit, prevEnabled, prevActive, &err);
        return {ok, false, ok ? i18nc("startup", "%1 is back to how it was.", unit) : err};
    }
    if (e.kind == QLatin1String("swappiness")) {
        const int prev = pl.value(QStringLiteral("prev")).toInt(60);
        const bool hadConf = pl.value(QStringLiteral("hadConf")).toBool();
        const QString conf = pl.value(QStringLiteral("confContent")).toString();
        QString script = QStringLiteral("sysctl -w vm.swappiness=%1\n").arg(prev);
        script += restoreRootFileCmd(QStringLiteral("/etc/sysctl.d/99-ktune-swappiness.conf"), hadConf, conf);
        return runPkexecScript(script);
    }
    return {false, false, i18nc("rollback", "This version of KTune cannot undo this change (%1).", e.kind)};
}

} // namespace

namespace
{
// Actions run on a thread pool; without this, two concurrent
// load-append-save cycles lose an entry (and with it, its rollback).
QRecursiveMutex g_historyMutex;
}

QList<OsChangeEntry> OsHistoryManager::loadEntries()
{
    QList<OsChangeEntry> list;
    QFile f(historyFilePath());
    if (!f.open(QIODevice::ReadOnly)) {
        return list;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    for (const QJsonValue &v : doc.array()) {
        const QJsonObject o = v.toObject();
        list.append({
            o.value(QStringLiteral("id")).toString(),
            o.value(QStringLiteral("timestampIso")).toString(),
            o.value(QStringLiteral("kind")).toString(),
            o.value(QStringLiteral("title")).toString(),
            o.value(QStringLiteral("summary")).toString(),
            o.value(QStringLiteral("reverted")).toBool(),
            o.value(QStringLiteral("rollbackPayload")).toObject(),
        });
    }
    return list;
}

bool OsHistoryManager::saveEntries(const QList<OsChangeEntry> &entries)
{
    // Keep at most 60 entries, dropping the oldest *reverted* ones first.
    // Unreverted entries hold the original state and are never dropped.
    QList<OsChangeEntry> kept = entries;
    while (kept.size() > 60) {
        const auto it = std::find_if(kept.begin(), kept.end(), [](const OsChangeEntry &e) { return e.reverted; });
        if (it == kept.end()) {
            break;
        }
        kept.erase(it);
    }
    QJsonArray arr;
    for (const OsChangeEntry &e : std::as_const(kept)) {
        QJsonObject o;
        o[QStringLiteral("id")] = e.id;
        o[QStringLiteral("timestampIso")] = e.timestampIso;
        o[QStringLiteral("kind")] = e.kind;
        o[QStringLiteral("title")] = e.title;
        o[QStringLiteral("summary")] = e.summary;
        o[QStringLiteral("reverted")] = e.reverted;
        o[QStringLiteral("rollbackPayload")] = e.rollbackPayload;
        arr.append(o);
    }
    QDir().mkpath(QFileInfo(historyFilePath()).absolutePath());
    QFile f(historyFilePath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    return true;
}

QString OsHistoryManager::displaySummary(const OsChangeEntry &e)
{
    const QJsonObject pl = e.rollbackPayload;
    if (e.kind == QLatin1String("power_profile")) {
        return i18nc("history", "Before: %1", powerProfileName(pl.value(QStringLiteral("prev")).toString()));
    }
    if (e.kind == QLatin1String("scx")) {
        return i18nc("history", "Before: %1", schedulerName(pl.value(QStringLiteral("prevSched")).toString()));
    }
    if (e.kind == QLatin1String("swappiness")) {
        return i18nc("history", "Before: %1", QString::number(pl.value(QStringLiteral("prev")).toInt()));
    }
    if (e.kind == QLatin1String("wait_online")) {
        return i18nc("history", "Before: %1", pl.value(QStringLiteral("prevEnabled")).toBool() ? i18nc("service state", "on") : i18nc("service state", "off"));
    }
    if (pl.contains(QStringLiteral("prevEnabled")) && pl.contains(QStringLiteral("prevActive"))) {
        const bool enabled = pl.value(QStringLiteral("prevEnabled")).toBool();
        const bool active = pl.value(QStringLiteral("prevActive")).toBool();
        return enabled ? (active ? i18nc("history", "Before: started at boot and was running") : i18nc("history", "Before: started at boot, but was stopped"))
                       : (active ? i18nc("history", "Before: was running, but did not start at boot") : i18nc("history", "Before: off"));
    }
    return e.summary;
}

void OsHistoryManager::appendEntry(const OsChangeEntry &entry)
{
    QMutexLocker lock(&g_historyMutex);
    auto entries = loadEntries();
    entries.append(entry);
    saveEntries(entries);
}

ActionOutcome OsHistoryManager::applyPowerProfileReversible(const QString &newProfile, const QString &previousProfile)
{
    const QString prev = previousProfile.isEmpty() ? QStringLiteral("balanced") : previousProfile;
    const ActionOutcome res = Optimizer::setPowerProfile(newProfile);
    if (res.ok && prev != newProfile) {
        OsChangeEntry e;
        e.id = newId(QStringLiteral("power_profile"));
        e.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
        e.kind = QStringLiteral("power_profile");
        e.title = i18nc("history", "Power profile: %1 → %2", powerProfileName(prev), powerProfileName(newProfile));
        e.rollbackPayload = {{QStringLiteral("prev"), prev}};
        e.summary = displaySummary(e);
        appendEntry(e);
    }
    return res;
}

ActionOutcome OsHistoryManager::applyScxReversible(const QString &newSched, const QString &newMode, const QString &prevSched, const QString &prevMode)
{
    bool hadToml = false;
    const QString toml = readFileStr(QStringLiteral("/etc/scx_loader.toml"), &hadToml);
    const ActionOutcome res = Optimizer::switchScxScheduler(newSched, newMode);
    if (res.ok) {
        OsChangeEntry e;
        e.id = newId(QStringLiteral("scx"));
        e.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
        e.kind = QStringLiteral("scx");
        e.title = i18nc("history", "CPU scheduler: %1 → %2", schedulerName(prevSched), schedulerName(newSched));
        e.rollbackPayload = {
            {QStringLiteral("prevSched"), prevSched.isEmpty() ? QStringLiteral("none") : prevSched.toLower()},
            {QStringLiteral("prevMode"), prevMode.isEmpty() ? QStringLiteral("auto") : prevMode.toLower()},
            {QStringLiteral("hadToml"), hadToml},
            {QStringLiteral("tomlContent"), toml},
        };
        e.summary = displaySummary(e);
        appendEntry(e);
    }
    return res;
}

ActionOutcome OsHistoryManager::applyEarlyOomReversible(bool enable, bool protectWayland, bool prevEnabled, bool prevActive)
{
    bool hadCfg = false;
    const QString cfg = readFileStr(QStringLiteral("/etc/default/earlyoom"), &hadCfg);
    const ActionOutcome res = Optimizer::setEarlyOomEnabled(enable, protectWayland);
    if (res.ok) {
        OsChangeEntry e;
        e.id = newId(QStringLiteral("earlyoom"));
        e.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
        e.kind = QStringLiteral("earlyoom");
        e.title = enable ? i18nc("history", "Freeze protection turned on (earlyoom)") : i18nc("history", "Freeze protection turned off (earlyoom)");
        e.rollbackPayload = {
            {QStringLiteral("prevEnabled"), prevEnabled},
            {QStringLiteral("prevActive"), prevActive},
            {QStringLiteral("hadCfg"), hadCfg},
            {QStringLiteral("cfgContent"), cfg},
        };
        e.summary = displaySummary(e);
        appendEntry(e);
    }
    return res;
}

ActionOutcome OsHistoryManager::applyWaitOnlineReversible(bool enable, bool prevEnabled)
{
    const ActionOutcome res = Optimizer::setWaitOnlineEnabled(enable);
    if (res.ok) {
        OsChangeEntry e;
        e.id = newId(QStringLiteral("wait_online"));
        e.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
        e.kind = QStringLiteral("wait_online");
        e.title = enable ? i18nc("history", "The boot now waits for the network") : i18nc("history", "The boot no longer waits for the network");
        e.rollbackPayload = {{QStringLiteral("prevEnabled"), prevEnabled}};
        e.summary = displaySummary(e);
        appendEntry(e);
    }
    return res;
}

ActionOutcome OsHistoryManager::applyWifiPowerSaveReversible(bool disablePowersave, bool prevConfExists)
{
    Q_UNUSED(prevConfExists);
    bool hadConf = false;
    const QString conf = readFileStr(QStringLiteral("/etc/NetworkManager/conf.d/wifi-powersave-off.conf"), &hadConf);
    const ActionOutcome res = Optimizer::setWifiPowerSaveDisabled(disablePowersave);
    if (res.ok) {
        OsChangeEntry e;
        e.id = newId(QStringLiteral("wifi_powersave"));
        e.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
        e.kind = QStringLiteral("wifi_powersave");
        e.title = disablePowersave ? i18nc("history", "Wi-Fi power saving turned off") : i18nc("history", "Wi-Fi power saving back to the default");
        e.summary = hadConf ? i18nc("history", "The previous settings file was saved.") : i18nc("history", "There was no settings file before.");
        e.rollbackPayload = {
            {QStringLiteral("hadConf"), hadConf},
            {QStringLiteral("confContent"), conf},
        };
        appendEntry(e);
    }
    return res;
}

ActionOutcome OsHistoryManager::applyVaapiReversible(bool enable, bool disableAv1InFirefox)
{
    const QString home = QDir::homePath();
    const QString envPath = home + QStringLiteral("/.config/environment.d/vaapi.conf");
    const QString chromPath = home + QStringLiteral("/.config/chromium-flags.conf");
    bool hadEnv = false;
    const QString envContent = readFileStr(envPath, &hadEnv);
    bool hadChrom = false;
    const QString chromContent = readFileStr(chromPath, &hadChrom);

    QJsonArray ffArr;
    const QString mozillaBase = QDir(home + QStringLiteral("/.config/mozilla/firefox")).exists()
        ? home + QStringLiteral("/.config/mozilla/firefox")
        : home + QStringLiteral("/.mozilla/firefox");
    for (const QString &prof : QDir(mozillaBase).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!QFileInfo::exists(mozillaBase + QLatin1Char('/') + prof + QStringLiteral("/prefs.js"))) {
            continue;
        }
        const QString ujsPath = mozillaBase + QLatin1Char('/') + prof + QStringLiteral("/user.js");
        bool existed = false;
        const QString content = readFileStr(ujsPath, &existed);
        ffArr.append(QJsonObject{{QStringLiteral("path"), ujsPath}, {QStringLiteral("existed"), existed}, {QStringLiteral("content"), content}});
    }

    const ActionOutcome res = Optimizer::configureUserVaapi(enable, disableAv1InFirefox);
    if (res.ok) {
        OsChangeEntry e;
        e.id = newId(QStringLiteral("vaapi"));
        e.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
        e.kind = QStringLiteral("vaapi");
        e.title = enable ? i18nc("history", "Video playback on the GPU turned on in the browsers") : i18nc("history", "Video playback on the GPU turned off in the browsers");
        e.summary = i18nc("history", "The previous Firefox and Chromium settings were saved.");
        e.rollbackPayload = {
            {QStringLiteral("envPath"), envPath},
            {QStringLiteral("hadEnv"), hadEnv},
            {QStringLiteral("envContent"), envContent},
            {QStringLiteral("chromPath"), chromPath},
            {QStringLiteral("hadChrom"), hadChrom},
            {QStringLiteral("chromContent"), chromContent},
            {QStringLiteral("firefoxFiles"), ffArr},
        };
        appendEntry(e);
    }
    return res;
}

ActionOutcome OsHistoryManager::applyBalooReversible()
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/baloofilerc");
    bool existed = false;
    const QString prev = readFileStr(path, &existed);
    const ActionOutcome res = Optimizer::configureBalooExclusions(true);
    if (res.ok) {
        OsChangeEntry e;
        e.id = newId(QStringLiteral("baloo"));
        e.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
        e.kind = QStringLiteral("baloo");
        e.title = i18nc("history", "File search now skips build folders");
        e.summary = existed ? i18nc("history", "The previous settings file was saved.") : i18nc("history", "There was no settings file before.");
        e.rollbackPayload = {
            {QStringLiteral("path"), path},
            {QStringLiteral("existed"), existed},
            {QStringLiteral("content"), prev},
        };
        appendEntry(e);
    }
    return res;
}

ActionOutcome OsHistoryManager::applyWifiDnsResetReversible(const QString &profileName)
{
    const QString out = runSimple(QStringLiteral("nmcli"),
                                  {QStringLiteral("-t"), QStringLiteral("-f"),
                                   QStringLiteral("ipv4.dns,ipv6.dns,ipv4.ignore-auto-dns,ipv6.ignore-auto-dns,connection.dns-over-tls"),
                                   QStringLiteral("connection"), QStringLiteral("show"), profileName});
    QJsonObject pl;
    pl[QStringLiteral("profile")] = profileName;
    for (const QString &row : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const int c = row.indexOf(QLatin1Char(':'));
        if (c <= 0) {
            continue;
        }
        const QString k = row.left(c);
        const QString v = row.mid(c + 1).trimmed();
        if (k == QLatin1String("ipv4.dns")) {
            pl[QStringLiteral("ipv4Dns")] = (v == QLatin1String("--")) ? QString() : v;
        } else if (k == QLatin1String("ipv6.dns")) {
            pl[QStringLiteral("ipv6Dns")] = (v == QLatin1String("--")) ? QString() : v;
        } else if (k == QLatin1String("ipv4.ignore-auto-dns")) {
            pl[QStringLiteral("ignoreAuto4")] = v;
        } else if (k == QLatin1String("ipv6.ignore-auto-dns")) {
            pl[QStringLiteral("ignoreAuto6")] = v;
        } else if (k == QLatin1String("connection.dns-over-tls")) {
            pl[QStringLiteral("dotMode")] = v.section(QLatin1Char(' '), 0, 0);
        }
    }

    QString err;
    const bool ok = NetProbe::resetWifiProfileDnsToAuto(profileName, &err);
    if (ok) {
        OsChangeEntry e;
        e.id = newId(QStringLiteral("wifi_dns"));
        e.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
        e.kind = QStringLiteral("wifi_dns");
        e.title = i18nc("history", "Reset Wi-Fi DNS to DHCP Auto (%1)", profileName);
        e.summary = i18nc("history", "Previous DNS: %1 · DoT: %2",
                          pl.value(QStringLiteral("ipv4Dns")).toString().isEmpty() ? QStringLiteral("DHCP") : pl.value(QStringLiteral("ipv4Dns")).toString(),
                          pl.value(QStringLiteral("dotMode")).toString(QStringLiteral("default")));
        e.rollbackPayload = pl;
        appendEntry(e);
        return {true, false, i18nc("net", "Reset DNS & DoT to router DHCP automatic on %1.", profileName)};
    }
    return {false, false, err};
}

ActionOutcome OsHistoryManager::applyStartupToggleReversible(const QString &sourceKind, const QString &filePath, bool enabled, bool prevEnabled, bool prevActive, bool applyNow)
{
    if (sourceKind == QLatin1String("autostart")) {
        bool existed = false;
        const QString prevContent = readFileStr(filePath, &existed);
        QString err;
        if (!ServiceManager::setAutostartEnabled(filePath, enabled, &err)) {
            return {false, false, err};
        }
        const QString startupName = ServiceManager::parseDesktopEntry(prevContent, filePath).name;
        OsChangeEntry e;
        e.id = newId(QStringLiteral("startup_autostart"));
        e.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
        e.kind = QStringLiteral("startup_autostart");
        e.title = enabled ? i18nc("history", "Starts at login: %1", startupName) : i18nc("history", "No longer starts at login: %1", startupName);
        e.summary = i18nc("history", "The original startup file was saved.");
        e.rollbackPayload = {{QStringLiteral("path"), filePath}, {QStringLiteral("content"), prevContent}};
        appendEntry(e);
        return {true, false, enabled ? i18nc("startup", "%1 will start at login.", startupName) : i18nc("startup", "%1 will no longer start at login.", startupName)};
    }
    if (sourceKind == QLatin1String("user-unit")) {
        QString err;
        if (!ServiceManager::setUserUnitState(filePath, enabled, applyNow, &err)) {
            return {false, false, err};
        }
        OsChangeEntry e;
        e.id = newId(QStringLiteral("startup_user_unit"));
        e.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
        e.kind = QStringLiteral("startup_user_unit");
        e.title = enabled ? i18nc("history", "Service turned on: %1", filePath) : i18nc("history", "Service turned off: %1", filePath);
        e.rollbackPayload = {{QStringLiteral("unit"), filePath}, {QStringLiteral("prevEnabled"), prevEnabled}, {QStringLiteral("prevActive"), prevActive}};
        e.summary = displaySummary(e);
        appendEntry(e);
        return {true, false, enabled ? i18nc("startup", "%1 was turned on.", filePath) : i18nc("startup", "%1 was turned off.", filePath)};
    }
    if (sourceKind == QLatin1String("system-unit")) {
        QString err;
        if (!ServiceManager::setSystemUnitState(filePath, enabled, applyNow, &err)) {
            return {false, false, err};
        }
        OsChangeEntry e;
        e.id = newId(QStringLiteral("startup_system_unit"));
        e.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
        e.kind = QStringLiteral("startup_system_unit");
        e.title = enabled ? i18nc("history", "Service turned on: %1", filePath) : i18nc("history", "Service turned off: %1", filePath);
        e.rollbackPayload = {{QStringLiteral("unit"), filePath}, {QStringLiteral("prevEnabled"), prevEnabled}, {QStringLiteral("prevActive"), prevActive}};
        e.summary = displaySummary(e);
        appendEntry(e);
        return {true, false, enabled ? i18nc("startup", "%1 was turned on.", filePath) : i18nc("startup", "%1 was turned off.", filePath)};
    }
    return {false, false, i18nc("error", "This item cannot be changed.")};
}

ActionOutcome OsHistoryManager::applySwappinessReversible(int newSwappiness, int prevSwappiness)
{
    const int val = qBound(1, newSwappiness, 200);
    bool hadConf = false;
    const QString conf = readFileStr(QStringLiteral("/etc/sysctl.d/99-ktune-swappiness.conf"), &hadConf);
    const QString script = QStringLiteral(
        "mkdir -p /etc/sysctl.d\n"
        "printf '# Managed by KTune\\nvm.swappiness=%1\\n' > /etc/sysctl.d/99-ktune-swappiness.conf\n"
        "sysctl -w vm.swappiness=%1\n").arg(val);
    const ActionOutcome res = runPkexecScript(script);
    if (res.ok) {
        OsChangeEntry e;
        e.id = newId(QStringLiteral("swappiness"));
        e.timestampIso = QDateTime::currentDateTime().toString(Qt::ISODate);
        e.kind = QStringLiteral("swappiness");
        e.title = i18nc("history", "Swap usage (swappiness): %1 → %2", prevSwappiness, val);
        e.rollbackPayload = {
            {QStringLiteral("prev"), prevSwappiness},
            {QStringLiteral("hadConf"), hadConf},
            {QStringLiteral("confContent"), conf},
        };
        e.summary = displaySummary(e);
        appendEntry(e);
        return {true, false, i18nc("status", "Swappiness set to %1.", val)};
    }
    return res;
}

ActionOutcome OsHistoryManager::revertById(const QString &id)
{
    QMutexLocker lock(&g_historyMutex);
    auto entries = loadEntries();
    for (int i = entries.size() - 1; i >= 0; --i) {
        if (entries.at(i).id == id && !entries.at(i).reverted) {
            const ActionOutcome r = executeRevert(entries.at(i));
            if (r.ok) {
                entries[i].reverted = true;
                saveEntries(entries);
            }
            return r;
        }
    }
    return {false, false, i18nc("rollback", "This change was already undone.")};
}

ActionOutcome OsHistoryManager::revertAllActive()
{
    QMutexLocker lock(&g_historyMutex);
    auto entries = loadEntries();
    int count = 0;
    for (int i = entries.size() - 1; i >= 0; --i) {
        if (entries.at(i).reverted) {
            continue;
        }
        const ActionOutcome r = executeRevert(entries.at(i));
        if (!r.ok) {
            saveEntries(entries);
            return r;
        }
        entries[i].reverted = true;
        ++count;
    }
    saveEntries(entries);
    if (count == 0) {
        return {true, false, i18nc("rollback", "There is nothing to undo.")};
    }
    return {true, false, i18ncp("rollback", "%1 change undone.", "%1 changes undone.", count)};
}

} // namespace KTune
