// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "boostmanager.h"
#include "optimizer.h"

#include <KLocalizedString>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

namespace KTune
{

namespace
{
// balooctl6 can hang; never wait on it without a timeout.
bool runBalooCtl(const QString &verb)
{
    QProcess p;
    p.start(QStringLiteral("balooctl6"), {verb});
    if (!p.waitForFinished(10000)) {
        p.kill();
        return false;
    }
    return p.exitCode() == 0;
}

QString logLine(const QString &setting, const ActionOutcome &r)
{
    return i18nc("boost log, setting: result", "%1: %2", setting, r.ok ? i18nc("boost log", "done") : r.message) + QLatin1Char('\n');
}

QString rollbackFilePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/ktune/rollback.json");
}

} // namespace

QList<BoostProfileSpec> BoostManager::availableProfiles(bool scxInstalled)
{
    return {
        {
            QStringLiteral("balanced"),
            i18nc("boost", "Everyday use"),
            i18nc("boost", "Balances speed, noise and battery."),
            i18nc("tradeoff", "None for everyday tasks."),
            QStringLiteral("balanced"),
            scxInstalled ? QStringLiteral("bpfland") : QStringLiteral("none"),
            QStringLiteral("auto"),
            false,
            QStringLiteral("powerprofilesctl set balanced && scxctl switch -s bpfland -m auto && balooctl6 resume"),
        },
        {
            QStringLiteral("dev"),
            i18nc("boost", "Development"),
            i18nc("boost", "Compiles faster without freezing the desktop. Pauses file indexing."),
            i18nc("tradeoff", "More fan noise and power use. New files don't show up in the search while it is active."),
            QStringLiteral("performance"),
            scxInstalled ? QStringLiteral("bpfland") : QStringLiteral("none"),
            QStringLiteral("auto"),
            true,
            QStringLiteral("powerprofilesctl set performance && scxctl switch -s bpfland -m auto && balooctl6 suspend"),
        },
        {
            QStringLiteral("gaming"),
            i18nc("boost", "Gaming"),
            i18nc("boost", "Steadier frame rate, with the processor at full speed. Pauses file indexing."),
            i18nc("tradeoff", "The most heat and power use. Keep the computer plugged in."),
            QStringLiteral("performance"),
            scxInstalled ? QStringLiteral("lavd") : QStringLiteral("none"),
            QStringLiteral("gaming"),
            true,
            QStringLiteral("powerprofilesctl set performance && scxctl switch -s lavd -m gaming && balooctl6 suspend"),
        },
        {
            QStringLiteral("battery"),
            i18nc("boost", "Save battery"),
            i18nc("boost", "Slows the processor down for a quieter computer and longer battery life."),
            i18nc("tradeoff", "Heavy tasks take longer."),
            QStringLiteral("power-saver"),
            scxInstalled ? QStringLiteral("bpfland") : QStringLiteral("none"),
            QStringLiteral("powersave"),
            false,
            QStringLiteral("powerprofilesctl set power-saver && scxctl switch -s bpfland -m powersave"),
        },
    };
}

BoostRollbackState BoostManager::loadRollbackState()
{
    BoostRollbackState s;
    QFile f(rollbackFilePath());
    if (!f.open(QIODevice::ReadOnly)) {
        return s;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        return s;
    }
    const QJsonObject o = doc.object();
    s.active = o.value(QStringLiteral("active")).toBool(false);
    s.activeProfileId = o.value(QStringLiteral("activeProfileId")).toString();
    s.activeProfileName = o.value(QStringLiteral("activeProfileName")).toString();
    s.appliedAtIso = o.value(QStringLiteral("appliedAtIso")).toString();
    s.previousPowerProfile = o.value(QStringLiteral("previousPowerProfile")).toString();
    s.previousScxScheduler = o.value(QStringLiteral("previousScxScheduler")).toString();
    s.previousScxMode = o.value(QStringLiteral("previousScxMode")).toString();
    s.balooWasRunning = o.value(QStringLiteral("balooWasRunning")).toBool(false);
    return s;
}

bool BoostManager::saveRollbackState(const BoostRollbackState &state)
{
    const QString path = rollbackFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonObject o;
    o.insert(QStringLiteral("active"), state.active);
    o.insert(QStringLiteral("activeProfileId"), state.activeProfileId);
    o.insert(QStringLiteral("activeProfileName"), state.activeProfileName);
    o.insert(QStringLiteral("appliedAtIso"), state.appliedAtIso);
    o.insert(QStringLiteral("previousPowerProfile"), state.previousPowerProfile);
    o.insert(QStringLiteral("previousScxScheduler"), state.previousScxScheduler);
    o.insert(QStringLiteral("previousScxMode"), state.previousScxMode);
    o.insert(QStringLiteral("balooWasRunning"), state.balooWasRunning);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    return true;
}

ActionOutcome BoostManager::applyBoostProfile(const QString &profileId, const SystemSnapshot &cur, QString *auditLogOut)
{
    const bool hasScx = !QStandardPaths::findExecutable(QStringLiteral("scxctl")).isEmpty();
    const auto list = availableProfiles(hasScx);
    BoostProfileSpec spec;
    bool found = false;
    for (const auto &p : list) {
        if (p.id == profileId) {
            spec = p;
            found = true;
            break;
        }
    }
    if (!found) {
        return {false, false, i18nc("boost", "Unknown profile: %1", profileId)};
    }

    // Preserve baseline only if there isn't an un-reverted boost snapshot already saved
    BoostRollbackState rb = loadRollbackState();
    if (!rb.active) {
        rb.previousPowerProfile = cur.powerProfile.isEmpty() ? QStringLiteral("balanced") : cur.powerProfile;
        rb.previousScxScheduler = cur.scxScheduler.isEmpty() ? QStringLiteral("none") : cur.scxScheduler.toLower();
        rb.previousScxMode = cur.scxMode.isEmpty() ? QStringLiteral("auto") : cur.scxMode.toLower();
        rb.balooWasRunning = cur.balooRunning;
    }

    QString log;
    bool allOk = true;
    if (!spec.targetPowerProfile.isEmpty()) {
        const auto pr = Optimizer::setPowerProfile(spec.targetPowerProfile);
        allOk = allOk && pr.ok;
        log += logLine(i18nc("boost log", "Power profile"), pr);
    }

    if (hasScx && !spec.targetScxScheduler.isEmpty()) {
        const auto sr = Optimizer::switchScxScheduler(spec.targetScxScheduler, spec.targetScxMode);
        if (sr.cancelled) {
            if (auditLogOut) {
                *auditLogOut = log;
            }
            return sr;
        }
        allOk = allOk && sr.ok;
        log += logLine(i18nc("boost log", "CPU scheduler"), sr);
    }

    if (!QStandardPaths::findExecutable(QStringLiteral("balooctl6")).isEmpty()) {
        if (spec.pauseBaloo) {
            runBalooCtl(QStringLiteral("suspend"));
            log += i18nc("boost log", "File indexing: paused") + QLatin1Char('\n');
        } else if (rb.balooWasRunning) {
            runBalooCtl(QStringLiteral("resume"));
            log += i18nc("boost log", "File indexing: resumed") + QLatin1Char('\n');
        }
    }

    rb.active = true;
    rb.activeProfileId = spec.id;
    rb.activeProfileName = spec.name;
    rb.appliedAtIso = QDateTime::currentDateTime().toString(Qt::ISODate);
    saveRollbackState(rb);

    if (auditLogOut) {
        *auditLogOut = log;
    }
    // The baseline is saved even after a partial failure, so it can be restored.
    if (!allOk) {
        return {false, false, i18nc("boost", "Profile \"%1\" was only partly applied:\n%2", spec.name, log)};
    }
    return {true, false, i18nc("boost", "Profile \"%1\" applied. You can restore the previous settings at any time.", spec.name)};
}

ActionOutcome BoostManager::rollbackBoost(QString *auditLogOut)
{
    BoostRollbackState rb = loadRollbackState();
    if (!rb.active) {
        return {true, false, i18nc("boost", "No profile is active.")};
    }

    QString log;
    bool allOk = true;
    if (!rb.previousPowerProfile.isEmpty()) {
        const auto pr = Optimizer::setPowerProfile(rb.previousPowerProfile);
        allOk = allOk && pr.ok;
        log += logLine(i18nc("boost log", "Power profile"), pr);
    }
    if (!QStandardPaths::findExecutable(QStringLiteral("scxctl")).isEmpty() && !rb.previousScxScheduler.isEmpty()) {
        const auto sr = Optimizer::switchScxScheduler(rb.previousScxScheduler, rb.previousScxMode.isEmpty() ? QStringLiteral("auto") : rb.previousScxMode);
        if (sr.cancelled) {
            if (auditLogOut) {
                *auditLogOut = log;
            }
            return sr;
        }
        allOk = allOk && sr.ok;
        log += logLine(i18nc("boost log", "CPU scheduler"), sr);
    }
    if (rb.balooWasRunning && !QStandardPaths::findExecutable(QStringLiteral("balooctl6")).isEmpty()) {
        const bool resumed = runBalooCtl(QStringLiteral("resume"));
        log += (resumed ? i18nc("boost log", "File indexing: resumed") : i18nc("boost log", "File indexing: could not be resumed")) + QLatin1Char('\n');
    }

    if (auditLogOut) {
        *auditLogOut = log;
    }
    if (!allOk) {
        // Keep the saved baseline so the user can retry the restore.
        return {false, false, i18nc("boost", "Some settings could not be restored. They are still saved, so you can try again.\n%1", log)};
    }
    rb.active = false;
    saveRollbackState(rb);
    return {true, false, i18nc("boost", "Previous settings restored.")};
}

} // namespace KTune
