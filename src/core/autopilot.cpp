// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "autopilot.h"
#include "cleanengine.h"
#include "sysprobe.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KNotification>
#include <KSharedConfig>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QVariantMap>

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
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/ktune/history.json");
}

} // namespace

AutopilotConfig Autopilot::loadConfig()
{
    auto cfg = KSharedConfig::openConfig(QStringLiteral("ktunerc"));
    KConfigGroup g = cfg->group(QStringLiteral("Autopilot"));
    AutopilotConfig ac;
    ac.enabled = g.readEntry("enabled", false);
    ac.diskWarnPercent = g.readEntry("diskWarnPercent", 80);
    ac.cleanThumbnails = g.readEntry("cleanThumbnails", true);
    ac.cleanBrowserCache = g.readEntry("cleanBrowserCache", true);
    ac.cleanPlasmaCache = g.readEntry("cleanPlasmaCache", true);
    ac.cleanTrash = g.readEntry("cleanTrash", false);
    ac.enabled = ac.enabled || isSystemdTimerActive();
    return ac;
}

bool Autopilot::saveConfig(const AutopilotConfig &ac)
{
    auto cfg = KSharedConfig::openConfig(QStringLiteral("ktunerc"));
    KConfigGroup g = cfg->group(QStringLiteral("Autopilot"));
    g.writeEntry("enabled", ac.enabled);
    g.writeEntry("diskWarnPercent", qBound(60, ac.diskWarnPercent, 95));
    g.writeEntry("cleanThumbnails", ac.cleanThumbnails);
    g.writeEntry("cleanBrowserCache", ac.cleanBrowserCache);
    g.writeEntry("cleanPlasmaCache", ac.cleanPlasmaCache);
    g.writeEntry("cleanTrash", ac.cleanTrash);
    return g.sync();
}

bool Autopilot::isSystemdTimerActive()
{
    QProcess p;
    p.start(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("is-enabled"), QStringLiteral("ktune-autopilot.timer")});
    if (!p.waitForFinished(1500)) {
        return false;
    }
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed() == QLatin1String("enabled");
}

bool Autopilot::setSystemdTimerEnabled(bool enabled, QString *errorOut)
{
    const QString unitDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/systemd/user");
    const QString svcPath = unitDir + QStringLiteral("/ktune-autopilot.service");
    const QString timerPath = unitDir + QStringLiteral("/ktune-autopilot.timer");

    if (enabled) {
        QDir().mkpath(unitDir);
        QString exe = QStandardPaths::findExecutable(QStringLiteral("ktune"));
        if (exe.isEmpty()) {
            exe = QDir::homePath() + QStringLiteral("/.local/bin/ktune");
        }
        {
            QFile sf(svcPath);
            if (!sf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
                if (errorOut) {
                    *errorOut = i18nc("error", "Could not save the automatic cleanup: %1", svcPath);
                }
                return false;
            }
            const QString content = QStringLiteral(
                "[Unit]\n"
                "Description=KTune Weekly Safe Maintenance\n\n"
                "[Service]\n"
                "Type=oneshot\n"
                "ExecStart=%1 --autopilot\n")
                                        .arg(exe);
            sf.write(content.toUtf8());
        }
        {
            QFile tf(timerPath);
            if (!tf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
                if (errorOut) {
                    *errorOut = i18nc("error", "Could not save the automatic cleanup: %1", timerPath);
                }
                return false;
            }
            tf.write(
                "[Unit]\n"
                "Description=Run KTune Safe Autopilot weekly\n\n"
                "[Timer]\n"
                "OnCalendar=Sun 10:00\n"
                "Persistent=true\n\n"
                "[Install]\n"
                "WantedBy=timers.target\n");
        }
        runBounded(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("daemon-reload")});
        const int rc = runBounded(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("enable"), QStringLiteral("--now"), QStringLiteral("ktune-autopilot.timer")});
        if (rc != 0 && errorOut) {
            *errorOut = i18nc("error", "systemd refused to schedule the automatic cleanup.");
        }
        return rc == 0;
    }

    runBounded(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("disable"), QStringLiteral("--now"), QStringLiteral("ktune-autopilot.timer")});
    QFile::remove(timerPath);
    QFile::remove(svcPath);
    runBounded(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("daemon-reload")});
    return true;
}

QString Autopilot::runMaintenancePass(bool sendNotification)
{
    const AutopilotConfig cfg = loadConfig();
    const QList<CleanTarget> all = CleanEngine::scanAll();

    QStringList ids;
    if (cfg.cleanThumbnails) {
        ids << QStringLiteral("user_thumbnails");
    }
    if (cfg.cleanPlasmaCache) {
        ids << QStringLiteral("kde_plasma_cache");
    }
    if (cfg.cleanBrowserCache) {
        ids << QStringLiteral("browser_caches");
    }
    if (cfg.cleanTrash) {
        ids << QStringLiteral("trash_old"); // never what was deleted recently
    }

    const CleanResult res = CleanEngine::execute(all, ids, false);

    // Also inspect root disk threshold & system cache waiting for manual approval
    qint64 rootUsagePct = 0;
    const SystemSnapshot snap = SysProbe::collect();
    for (const DiskMountInfo &m : snap.mounts) {
        if (m.mountPoint == QLatin1String("/") && m.totalBytes > 0) {
            rootUsagePct = (m.usedBytes * 100) / m.totalBytes;
            break;
        }
    }

    qint64 systemPendingBytes = 0;
    for (const CleanTarget &t : all) {
        if (t.requiresRoot && t.safety == SafetyLevel::Safe) {
            systemPendingBytes += t.bytes;
        }
    }

    QString summary = i18nc("autopilot", "%1 freed.", QLocale().formattedDataSize(res.freedBytes));
    if (rootUsagePct >= cfg.diskWarnPercent) {
        summary += QLatin1Char(' ') + i18nc("autopilot", "The system disk is %1% full.", rootUsagePct);
    }
    if (systemPendingBytes > 512LL * 1024 * 1024) {
        summary += QLatin1Char(' ')
            + i18nc("autopilot", "Open KTune to clean another %1 of system cache.", QLocale().formattedDataSize(systemPendingBytes));
    }

    appendHistory(QStringLiteral("Autopilot"), res.freedBytes, summary);

    if (sendNotification) {
        auto *n = new KNotification(QStringLiteral("autopilotSummary"), KNotification::CloseOnTimeout);
        n->setTitle(QStringLiteral("KTune"));
        n->setText(summary);
        n->sendEvent();
    }
    return summary;
}

void Autopilot::appendHistory(const QString &action, qint64 freedBytes, const QString &details)
{
    const QString path = historyFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonArray arr;
    {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            if (doc.isArray()) {
                arr = doc.array();
            }
        }
    }
    QJsonObject obj;
    obj.insert(QStringLiteral("timestamp"), QDateTime::currentDateTime().toString(Qt::ISODate));
    obj.insert(QStringLiteral("action"), action);
    obj.insert(QStringLiteral("freedBytes"), double(freedBytes));
    obj.insert(QStringLiteral("details"), details);
    arr.prepend(obj);
    while (arr.size() > 50) {
        arr.removeLast();
    }
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    }
}

QVariantList Autopilot::recentHistory(int limit)
{
    QVariantList out;
    QFile f(historyFilePath());
    if (!f.open(QIODevice::ReadOnly)) {
        return out;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray()) {
        return out;
    }
    const QJsonArray arr = doc.array();
    const int n = qMin(limit, arr.size());
    for (int i = 0; i < n; ++i) {
        const QJsonObject obj = arr.at(i).toObject();
        const qint64 bytes = qint64(obj.value(QStringLiteral("freedBytes")).toDouble());
        out.append(QVariantMap{
            {QStringLiteral("timestamp"), QLocale().toString(QDateTime::fromString(obj.value(QStringLiteral("timestamp")).toString(), Qt::ISODate), QLocale::ShortFormat)},
            {QStringLiteral("action"), obj.value(QStringLiteral("action")).toString()},
            {QStringLiteral("freedBytes"), bytes},
            {QStringLiteral("freedText"), QLocale().formattedDataSize(bytes)},
            {QStringLiteral("details"), obj.value(QStringLiteral("details")).toString()},
        });
    }
    return out;
}

} // namespace KTune
