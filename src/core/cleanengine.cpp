// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "cleanengine.h"
#include "diskscanner.h"
#include "junkscanner.h"
#include "pathguard.h"
#include "privilegeexec.h"
#include "processmonitor.h"

#include <KLocalizedString>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QSaveFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

namespace KTune
{

namespace
{

qint64 parseHumanSize(const QString &numStr, const QString &unitStr)
{
    bool ok = false;
    const double val = QString(numStr).replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&ok);
    if (!ok || val <= 0) {
        return 0;
    }
    const QString u = unitStr.trimmed().toUpper();
    if (u.startsWith(QLatin1Char('K'))) {
        return qint64(val * 1024.0);
    }
    if (u.startsWith(QLatin1Char('M'))) {
        return qint64(val * 1024.0 * 1024.0);
    }
    if (u.startsWith(QLatin1Char('G'))) {
        return qint64(val * 1024.0 * 1024.0 * 1024.0);
    }
    if (u.startsWith(QLatin1Char('T'))) {
        return qint64(val * 1024.0 * 1024.0 * 1024.0 * 1024.0);
    }
    return qint64(val);
}

QString runCmd(const QString &exe, const QStringList &args, int timeoutMs = 4000, int *rcOut = nullptr)
{
    if (rcOut) {
        *rcOut = -1;
    }
    if (QStandardPaths::findExecutable(exe).isEmpty()) {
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
        return {};
    }
    if (rcOut && p.exitStatus() == QProcess::NormalExit) {
        *rcOut = p.exitCode();
    }
    return QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError()).trimmed();
}

qint64 sumExistingPaths(const QStringList &paths, int *countOut, const std::atomic_bool *cancel)
{
    qint64 total = 0;
    int items = 0;
    for (const QString &p : paths) {
        int subCount = 0;
        total += DiskScanner::directorySize(p, &subCount, cancel);
        items += subCount;
    }
    if (countOut) {
        *countOut = items;
    }
    return total;
}

bool removeContentsSafely(const QString &dirPath, const QString &homeDir, QStringList &errors)
{
    if (!CleanEngine::isSafeCleanPath(dirPath, homeDir)) {
        errors << i18nc("clean error", "Safety block prevented removing: %1", dirPath);
        return false;
    }
    const QFileInfo fi(dirPath);
    if (!fi.exists()) {
        return true;
    }
    if (fi.isFile() || fi.isSymLink()) {
        return QFile::remove(dirPath);
    }
    QDir d(dirPath);
    bool allOk = true;
    for (const QFileInfo &entry : d.entryInfoList(QDir::Files | QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot)) {
        if (entry.fileName() == QLatin1String(".git")) {
            continue;
        }
        if (entry.isDir() && !entry.isSymLink()) {
            if (!QDir(entry.absoluteFilePath()).removeRecursively()) {
                allOk = false;
                errors << i18nc("clean error", "Could not delete: %1", entry.absoluteFilePath());
            }
        } else {
            if (!QFile::remove(entry.absoluteFilePath())) {
                allOk = false;
                errors << i18nc("clean error", "Could not delete: %1", entry.absoluteFilePath());
            }
        }
    }
    return allOk;
}

// Removes the path itself (file, link or whole folder), after the same checks.
bool removeEntrySafely(const QString &path, const QString &homeDir, QStringList &errors)
{
    if (!CleanEngine::isSafeCleanPath(path, homeDir)) {
        errors << i18nc("clean error", "Safety block prevented removing: %1", path);
        return false;
    }
    const QFileInfo fi(path);
    const bool ok = (fi.isDir() && !fi.isSymLink()) ? QDir(path).removeRecursively() : QFile::remove(path);
    if (!ok) {
        errors << i18nc("clean error", "Could not delete: %1", path);
    }
    return ok;
}

struct BrowserCache {
    QString label;
    QStringList processNames; // comm of the main process
    QStringList paths;
};

// Caches of browsers that are open are left out: the browser keeps writing
// to them, so deleting frees nothing and can upset the running session.
QStringList findBrowserCacheDirs(const QString &home, const QSet<QString> &running, QStringList *skippedOut)
{
    QList<BrowserCache> browsers;
    const auto mozilla = [&home](const QString &label, const QStringList &procs, const QString &base) {
        BrowserCache b{label, procs, {}};
        const QDir d(home + base);
        for (const QString &sub : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            for (const QString &cName : {QStringLiteral("cache2"), QStringLiteral("startupCache"), QStringLiteral("thumbnails")}) {
                const QString p = d.filePath(sub) + QLatin1Char('/') + cName;
                if (QFileInfo::exists(p)) {
                    b.paths << p;
                }
            }
        }
        return b;
    };
    browsers << mozilla(QStringLiteral("Firefox"), {QStringLiteral("firefox"), QStringLiteral("firefox-bin"), QStringLiteral("firefox-esr")},
                        QStringLiteral("/.cache/mozilla/firefox"));
    browsers << mozilla(QStringLiteral("Thunderbird"), {QStringLiteral("thunderbird"), QStringLiteral("thunderbird-bin")},
                        QStringLiteral("/.cache/thunderbird"));
    const QList<BrowserCache> chromiumLike = {
        {QStringLiteral("Chromium"), {QStringLiteral("chromium")}, {home + QStringLiteral("/.cache/chromium")}},
        {QStringLiteral("Google Chrome"), {QStringLiteral("chrome"), QStringLiteral("google-chrome")}, {home + QStringLiteral("/.cache/google-chrome")}},
        {QStringLiteral("Microsoft Edge"), {QStringLiteral("msedge"), QStringLiteral("microsoft-edge")}, {home + QStringLiteral("/.cache/microsoft-edge")}},
        {QStringLiteral("Yandex"), {QStringLiteral("yandex_browser"), QStringLiteral("yandex-browser")}, {home + QStringLiteral("/.cache/yandex-browser")}},
    };
    for (BrowserCache b : chromiumLike) {
        b.paths.erase(std::remove_if(b.paths.begin(), b.paths.end(), [](const QString &p) { return !QFileInfo::exists(p); }), b.paths.end());
        browsers << b;
    }

    QStringList dirs;
    for (const BrowserCache &b : std::as_const(browsers)) {
        if (b.paths.isEmpty()) {
            continue;
        }
        const bool isRunning = std::any_of(b.processNames.cbegin(), b.processNames.cend(), [&running](const QString &n) { return running.contains(n); });
        if (isRunning) {
            if (skippedOut) {
                *skippedOut << b.label;
            }
            continue;
        }
        dirs << b.paths;
    }
    return dirs;
}

} // namespace

bool CleanEngine::isSafeCleanPath(const QString &path, const QString &homeDir)
{
    const QString clean = QDir::cleanPath(path);
    const QString home = QDir::cleanPath(homeDir.isEmpty() ? QDir::homePath() : homeDir);
    if (clean.isEmpty() || !clean.startsWith(QLatin1Char('/')) || clean == QLatin1String("/") || clean == home) {
        return false;
    }

    // A validação acima é léxica. Um symlink num componente intermediário (ex.: ~/.cache sendo
    // um link para fora do home) poderia escapar da allowlist. Resolvemos o diretório-pai real e
    // exigimos que o alvo continue sob o home; o componente final não é resolvido (um link final
    // é removido como link, não seguido).
    {
        const QFileInfo fi(clean);
        const QString realParent = QFileInfo(fi.absolutePath()).canonicalFilePath();
        if (!realParent.isEmpty()) {
            const QString realClean = QDir::cleanPath(realParent + QLatin1Char('/') + fi.fileName());
            if (realClean != home && !realClean.startsWith(home + QLatin1Char('/'))) {
                return false;
            }
        }
    }

    // Hard forbidden names & protected directories. Whole path segments are
    // compared, so ".git" is blocked but ".gitignore" or ".github" are not.
    for (const QString &seg : clean.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (seg == QLatin1String("..") || seg == QLatin1String(".git") || seg == QLatin1String(".ssh") || seg == QLatin1String(".gnupg")) {
            return false;
        }
    }
    if (clean.contains(QStringLiteral("/.local/share/ktasks")) || clean.contains(QStringLiteral("/.local/share/kwalletd"))) {
        return false;
    }

    const QStringList allowedUserPrefixes = {
        home + QStringLiteral("/.cache/"),
        home + QStringLiteral("/.local/share/Trash"),
        home + QStringLiteral("/.gradle/caches"),
        home + QStringLiteral("/.gradle/wrapper"),
        home + QStringLiteral("/.m2/repository"),
        home + QStringLiteral("/.cargo/registry"),
        home + QStringLiteral("/Downloads/"),
    };
    for (const QString &pref : allowedUserPrefixes) {
        if (clean == pref || clean.startsWith(pref)) {
            // Never allow deleting ~/.cache itself
            return clean != QDir::cleanPath(home + QStringLiteral("/.cache"));
        }
    }

    // Allowed explicit dev artifact folders inside user's home (never direct children like ~/build unless project dir)
    if (clean.startsWith(home + QLatin1Char('/'))) {
        const QString baseName = QFileInfo(clean).fileName();
        static const QStringList devNames = {
            QStringLiteral("node_modules"),
            QStringLiteral("target"),
            QStringLiteral("build"),
            QStringLiteral("dist"),
            QStringLiteral("__pycache__"),
            QStringLiteral(".pytest_cache"),
            QStringLiteral(".venv"),
            QStringLiteral(".gradle"), // offered by DiskScanner's stale-build scan
        };
        if (devNames.contains(baseName) || baseName.startsWith(QStringLiteral("cmake-build-"))) {
            return clean.count(QLatin1Char('/')) > home.count(QLatin1Char('/')) + 1;
        }
    }
    return false;
}

qint64 CleanEngine::parseJournalDiskUsageBytes(const QString &output)
{
    static const QRegularExpression re(QStringLiteral("take up\\s+([0-9.,]+)\\s*([KMGTP]?i?B|[KMGTP])"), QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(output);
    if (!m.hasMatch()) {
        return 0;
    }
    return parseHumanSize(m.captured(1), m.captured(2));
}

qint64 CleanEngine::parsePacCacheDryRunBytes(const QString &output, int *countOut)
{
    if (countOut) {
        *countOut = 0;
    }
    if (output.contains(QLatin1String("no candidate packages"), Qt::CaseInsensitive)) {
        return 0;
    }
    // paccache prints "4 candidates" (current) or "4 candidate packages" (older).
    static const QRegularExpression reCount(QStringLiteral("(\\d+)\\s+candidates?\\b.*disk space saved:\\s*([0-9.,]+)\\s*([KMGTP]?i?B|[KMGTP])"),
                                            QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    const auto m = reCount.match(output);
    if (m.hasMatch()) {
        if (countOut) {
            *countOut = m.captured(1).toInt();
        }
        return parseHumanSize(m.captured(2), m.captured(3));
    }
    static const QRegularExpression reBytes(QStringLiteral("disk space saved:\\s*([0-9.,]+)\\s*([KMGTP]?i?B|[KMGTP])"), QRegularExpression::CaseInsensitiveOption);
    if (const auto m2 = reBytes.match(output); m2.hasMatch()) {
        return parseHumanSize(m2.captured(1), m2.captured(2));
    }
    return 0;
}

QList<CleanTarget> CleanEngine::scanTrash(const QString &trashDir, int oldAfterDays, const QDateTime &now, const std::atomic_bool *cancel)
{
    CleanTarget oldT;
    oldT.id = QStringLiteral("trash_old");
    oldT.title = i18ncp("clean target", "Trash: items deleted more than %1 day ago", "Trash: items deleted more than %1 days ago", oldAfterDays);
    oldT.subtitle = i18nc("clean subtitle", "Deletes them for good. They have been in the Trash for a while, so you probably don't need them back.");
    oldT.category = QStringLiteral("trash");
    oldT.safety = SafetyLevel::Safe;
    oldT.defaultSelected = true;
    oldT.removeEntries = true;

    CleanTarget recentT;
    recentT.id = QStringLiteral("trash_recent");
    recentT.title = i18ncp("clean target", "Trash: items deleted in the last %1 day", "Trash: items deleted in the last %1 days", oldAfterDays);
    recentT.subtitle = i18nc("clean subtitle", "Deletes them for good. Until then you can still restore them from the Trash in Dolphin.");
    recentT.category = QStringLiteral("trash");
    recentT.safety = SafetyLevel::Caution;
    recentT.defaultSelected = false;
    recentT.removeEntries = true;

    const QDir filesDir(trashDir + QStringLiteral("/files"));
    const QDir infoDir(trashDir + QStringLiteral("/info"));
    QSet<QString> usedInfos;
    static const QRegularExpression dateRe(QStringLiteral("^DeletionDate=(.+)$"), QRegularExpression::MultilineOption);
    for (const QFileInfo &entry : filesDir.entryInfoList(QDir::Files | QDir::Dirs | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            break;
        }
        const QString infoPath = infoDir.filePath(entry.fileName() + QStringLiteral(".trashinfo"));
        QDateTime deleted;
        QFile info(infoPath);
        if (info.open(QIODevice::ReadOnly)) {
            usedInfos.insert(infoPath);
            const auto m = dateRe.match(QString::fromUtf8(info.read(4096)));
            if (m.hasMatch()) {
                deleted = QDateTime::fromString(m.captured(1).trimmed(), Qt::ISODate);
            }
        }
        // Without a date nobody can restore it to its place: treat it as old.
        CleanTarget &t = (!deleted.isValid() || deleted.daysTo(now) >= oldAfterDays) ? oldT : recentT;
        t.paths << entry.absoluteFilePath();
        if (usedInfos.contains(infoPath)) {
            t.paths << infoPath;
        }
        t.bytes += entry.isSymLink() ? 0 : DiskScanner::directorySize(entry.absoluteFilePath(), nullptr, cancel);
        ++t.itemCount;
    }
    // Descriptions whose file is already gone
    for (const QFileInfo &info : infoDir.entryInfoList({QStringLiteral("*.trashinfo")}, QDir::Files | QDir::Hidden)) {
        if (!usedInfos.contains(info.absoluteFilePath())) {
            oldT.paths << info.absoluteFilePath();
        }
    }

    QList<CleanTarget> out;
    for (const CleanTarget &t : {oldT, recentT}) {
        if (t.itemCount > 0) {
            out << t;
        }
    }
    return out;
}

QList<CleanTarget> CleanEngine::scanAll(const std::atomic_bool *cancel)
{
    QList<CleanTarget> targets;
    const QString home = QDir::homePath();

    // ---- Level 0 (Safe User) ----
    {
        CleanTarget t;
        t.id = QStringLiteral("user_thumbnails");
        t.title = i18nc("clean target", "Image and video thumbnails");
        t.subtitle = i18nc("clean subtitle", "Created again automatically when you open folders in Dolphin or an image viewer.");
        t.category = QStringLiteral("safe");
        t.safety = SafetyLevel::Safe;
        t.defaultSelected = true;
        t.paths = {home + QStringLiteral("/.cache/thumbnails")};
        t.bytes = sumExistingPaths(t.paths, &t.itemCount, cancel);
        t.available = t.bytes > 0;
        if (t.available) {
            targets.append(t);
        }
    }

    {
        CleanTarget t;
        t.id = QStringLiteral("kde_plasma_cache");
        t.title = i18nc("clean target", "Plasma and graphics cache");
        t.subtitle = i18nc("clean subtitle", "Compiled shaders and Plasma theme files, rebuilt when needed.");
        t.category = QStringLiteral("safe");
        t.safety = SafetyLevel::Safe;
        t.defaultSelected = true;
        t.paths = {
            home + QStringLiteral("/.cache/qtshadercache-x86_64-little_endian-lp64"),
            home + QStringLiteral("/.cache/mesa_shader_cache"),
            home + QStringLiteral("/.cache/mesa_shader_cache_db"),
            home + QStringLiteral("/.cache/kioexec"),
            home + QStringLiteral("/.cache/plasmashell/qmlcache"),
            home + QStringLiteral("/.cache/ktasks/qmlcache"),
            home + QStringLiteral("/.cache/discover"),
            home + QStringLiteral("/.cache/KDE"),
        };
        t.bytes = sumExistingPaths(t.paths, &t.itemCount, cancel);
        t.available = t.bytes > 0;
        if (t.available) {
            targets.append(t);
        }
    }

    const QSet<QString> running = ProcessMonitor::runningProcessNames();
    {
        QStringList skipped;
        CleanTarget t;
        t.id = QStringLiteral("browser_caches");
        t.title = i18nc("clean target", "Browser cache");
        t.subtitle = i18nc("clean subtitle", "Temporary files of Firefox, Chromium, Edge and Yandex. Logins, bookmarks and tabs are kept.");
        t.category = QStringLiteral("safe");
        t.safety = SafetyLevel::Safe;
        t.defaultSelected = true;
        t.paths = findBrowserCacheDirs(home, running, &skipped);
        if (!skipped.isEmpty()) {
            t.subtitle += QLatin1Char(' ')
                + i18nc("clean subtitle", "Left out because it is open: %1. Close it and scan again to include it.", skipped.join(QStringLiteral(", ")));
        }
        t.bytes = sumExistingPaths(t.paths, &t.itemCount, cancel);
        t.available = t.bytes > 0;
        if (t.available) {
            targets.append(t);
        }
    }

    // Only what has been in the Trash for a while is emptied by default.
    targets << scanTrash(home + QStringLiteral("/.local/share/Trash"), 30, QDateTime::currentDateTime(), cancel);

    {
        CleanTarget t;
        t.id = QStringLiteral("aur_helper_cache");
        t.title = i18nc("clean target", "AUR build files (paru and yay)");
        t.subtitle = i18nc("clean subtitle", "Leftovers from installing and updating AUR packages.");
        t.category = QStringLiteral("safe");
        t.safety = SafetyLevel::Safe;
        t.defaultSelected = true;
        t.paths = {home + QStringLiteral("/.cache/paru/clone"), home + QStringLiteral("/.cache/yay")};
        t.bytes = sumExistingPaths(t.paths, &t.itemCount, cancel);
        t.available = t.bytes > 0;
        if (t.available) {
            targets.append(t);
        }
    }

    // ---- Level 0 (Safe System — Root Batch) ----
    if (QFileInfo::exists(QStringLiteral("/var/lib/systemd/coredump"))) {
        int cnt = 0;
        const qint64 sz = DiskScanner::directorySize(QStringLiteral("/var/lib/systemd/coredump"), &cnt, cancel);
        if (sz > 0) {
            CleanTarget t;
            t.id = QStringLiteral("sys_coredumps");
            t.title = i18nc("clean target", "Crash reports (coredump)");
            t.subtitle = i18nc("clean subtitle", "Memory dumps saved when a program crashed. Only useful for debugging.");
            t.category = QStringLiteral("system");
            t.safety = SafetyLevel::Safe;
            t.requiresRoot = true;
            t.defaultSelected = true;
            t.bytes = sz;
            t.itemCount = cnt;
            t.commandTag = QStringLiteral("clean_coredumps");
            targets.append(t);
        }
    }

    {
        const qint64 jBytes = parseJournalDiskUsageBytes(runCmd(QStringLiteral("journalctl"), {QStringLiteral("--disk-usage")}));
        constexpr qint64 kKeepBytes = 50LL * 1024 * 1024;
        if (jBytes > kKeepBytes) {
            CleanTarget t;
            t.id = QStringLiteral("sys_journal_vacuum");
            t.title = i18nc("clean target", "System logs (keep the latest 50 MB)");
            t.subtitle = i18nc("clean subtitle", "Deletes the oldest entries of the systemd journal.");
            t.category = QStringLiteral("system");
            t.safety = SafetyLevel::Safe;
            t.requiresRoot = true;
            t.defaultSelected = true;
            t.bytes = jBytes - kKeepBytes;
            t.commandTag = QStringLiteral("vacuum_journal_50m");
            targets.append(t);
        }
    }

    if (!QStandardPaths::findExecutable(QStringLiteral("paccache")).isEmpty()) {
        int uninstCnt = 0;
        const qint64 uninstBytes = parsePacCacheDryRunBytes(runCmd(QStringLiteral("paccache"), {QStringLiteral("-d"), QStringLiteral("-u"), QStringLiteral("-k0")}), &uninstCnt);
        if (uninstBytes > 0) {
            CleanTarget t;
            t.id = QStringLiteral("pacman_uninstalled");
            t.title = i18nc("clean target", "Pacman cache: uninstalled packages");
            t.subtitle = i18nc("clean subtitle", "Downloaded files of packages you no longer have installed.");
            t.category = QStringLiteral("system");
            t.safety = SafetyLevel::Safe;
            t.requiresRoot = true;
            t.defaultSelected = true;
            t.bytes = uninstBytes;
            t.itemCount = uninstCnt;
            t.commandTag = QStringLiteral("paccache_ruk0");
            targets.append(t);
        }

        int oldCnt = 0;
        const qint64 oldBytes = parsePacCacheDryRunBytes(runCmd(QStringLiteral("paccache"), {QStringLiteral("-d"), QStringLiteral("-k2")}), &oldCnt);
        if (oldBytes > 0) {
            CleanTarget t;
            t.id = QStringLiteral("pacman_keep2");
            t.title = i18nc("clean target", "Pacman cache: old versions (keep 2)");
            t.subtitle = i18nc("clean subtitle", "Keeps the 2 newest versions of each package, so you can still downgrade.");
            t.category = QStringLiteral("system");
            t.safety = SafetyLevel::Safe;
            t.requiresRoot = true;
            t.defaultSelected = true;
            t.bytes = oldBytes;
            t.itemCount = oldCnt;
            t.commandTag = QStringLiteral("paccache_rk2");
            targets.append(t);
        }

        int k1Cnt = 0;
        const qint64 k1Bytes = parsePacCacheDryRunBytes(runCmd(QStringLiteral("paccache"), {QStringLiteral("-d"), QStringLiteral("-k1")}), &k1Cnt);
        if (k1Bytes > oldBytes) {
            CleanTarget t;
            t.id = QStringLiteral("pacman_keep1");
            t.title = i18nc("clean target", "Pacman cache: keep only 1 version");
            t.subtitle = i18nc("clean subtitle", "Also deletes the previous version, so you can no longer downgrade offline. The size is in addition to \"keep 2\".");
            t.category = QStringLiteral("system");
            t.safety = SafetyLevel::Caution;
            t.requiresRoot = true;
            t.defaultSelected = false;
            // k1Bytes already includes everything "keep 2" frees; show only the extra.
            t.bytes = k1Bytes - oldBytes;
            t.itemCount = qMax(0, k1Cnt - oldCnt);
            t.commandTag = QStringLiteral("paccache_rk1");
            targets.append(t);
        }
    }

    if (!QStandardPaths::findExecutable(QStringLiteral("flatpak")).isEmpty()) {
        // Not every flatpak release accepts "list --unused"; its error text must
        // never be mistaken for a list of runtimes.
        int rc = -1;
        const QString fpList = runCmd(QStringLiteral("flatpak"), {QStringLiteral("list"), QStringLiteral("--unused"), QStringLiteral("--columns=application")}, 4000, &rc);
        const QStringList unused = rc == 0 ? fpList.split(QLatin1Char('\n'), Qt::SkipEmptyParts) : QStringList();
        if (!unused.isEmpty()) {
            CleanTarget t;
            t.id = QStringLiteral("flatpak_unused");
            t.title = i18nc("clean target", "Unused Flatpak runtimes (%1)", unused.size());
            t.subtitle = unused.join(QStringLiteral(", "));
            t.category = QStringLiteral("system");
            t.safety = SafetyLevel::Safe;
            t.requiresRoot = false;
            t.defaultSelected = true;
            t.itemCount = unused.size();
            t.commandTag = QStringLiteral("flatpak_unused");
            targets.append(t);
        }
    }

    // ---- Level 1 (Dev Cleanup) ----
    struct DevCacheSpec {
        QString id;
        QString title;
        QString subtitle;
        QString path;
        SafetyLevel safety;
        bool defSel;
    };
    const QList<DevCacheSpec> devCaches = {
        {QStringLiteral("dev_gradle"), i18nc("clean target", "Gradle cache"),
         i18nc("clean subtitle", "Libraries in ~/.gradle/caches, downloaded again on the next build."),
         home + QStringLiteral("/.gradle/caches"), SafetyLevel::Moderate, true},
        {QStringLiteral("dev_cargo"), i18nc("clean target", "Cargo cache (Rust)"),
         i18nc("clean subtitle", "Crates in ~/.cargo/registry, downloaded again on the next build."),
         home + QStringLiteral("/.cargo/registry"), SafetyLevel::Moderate, true},
        {QStringLiteral("dev_pip_uv"), i18nc("clean target", "Python cache (pip and uv)"),
         i18nc("clean subtitle", "Packages in ~/.cache/uv and ~/.cache/pip, downloaded again when needed."),
         home + QStringLiteral("/.cache/uv"), SafetyLevel::Moderate, true},
        {QStringLiteral("dev_jetbrains_logs"), i18nc("clean target", "JetBrains IDE cache"),
         i18nc("clean subtitle", "Indexes and logs in ~/.cache/JetBrains. Settings and plugins are kept; projects are indexed again."),
         home + QStringLiteral("/.cache/JetBrains"), SafetyLevel::Moderate, false},
        {QStringLiteral("dev_maven"), i18nc("clean target", "Maven local repository"),
         i18nc("clean subtitle", "Java libraries in ~/.m2/repository. Artifacts you installed only locally are lost."),
         home + QStringLiteral("/.m2/repository"), SafetyLevel::Caution, false},
        {QStringLiteral("dev_huggingface"), i18nc("clean target", "Hugging Face models"),
         i18nc("clean subtitle", "AI models in ~/.cache/huggingface. They can be large to download again. Ollama models are not touched."),
         home + QStringLiteral("/.cache/huggingface"), SafetyLevel::Caution, false},
    };
    for (const auto &spec : devCaches) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            break;
        }
        if (QFileInfo::exists(spec.path)) {
            int cnt = 0;
            qint64 sz = DiskScanner::directorySize(spec.path, &cnt, cancel);
            QStringList extraPaths{spec.path};
            if (spec.id == QLatin1String("dev_pip_uv") && QFileInfo::exists(home + QStringLiteral("/.cache/pip"))) {
                int c2 = 0;
                sz += DiskScanner::directorySize(home + QStringLiteral("/.cache/pip"), &c2, cancel);
                cnt += c2;
                extraPaths << (home + QStringLiteral("/.cache/pip"));
            }
            if (sz > 1024 * 1024) {
                CleanTarget t;
                t.id = spec.id;
                t.title = spec.title;
                t.subtitle = spec.subtitle;
                t.category = QStringLiteral("dev");
                t.safety = spec.safety;
                t.defaultSelected = spec.defSel;
                t.paths = extraPaths;
                t.bytes = sz;
                t.itemCount = cnt;
                targets.append(t);
            }
        }
    }

    // Scan inactive build/ & node_modules/ folders inside the usual projects folders
    for (const QString &dirName : {QStringLiteral("Projetos"), QStringLiteral("Projects"), QStringLiteral("projects"), QStringLiteral("dev"), QStringLiteral("src")}) {
        const QString projectsDir = home + QLatin1Char('/') + dirName;
        if (!QFileInfo(projectsDir).isDir()) {
            continue;
        }
        const auto artifacts = DiskScanner::scanInactiveDevArtifacts(projectsDir, 14, 15LL * 1024 * 1024, cancel);
        for (const DiskConsumer &dc : artifacts) {
            const bool isEnv = dc.kind == QLatin1String("python-env");
            CleanTarget t;
            t.id = QStringLiteral("artifact_") + QString::number(qHash(dc.path));
            t.title = isEnv ? i18nc("clean target", "Python environment: %1", dc.name) : i18nc("clean target", "Old build: %1", dc.name);
            t.subtitle = i18ncp("clean subtitle", "Unchanged for %1 day · %2", "Unchanged for %1 days · %2", dc.ageDays, dc.path);
            if (isEnv) {
                t.subtitle += QLatin1Char(' ') + i18nc("clean subtitle", "Packages installed in it must be installed again.");
            }
            t.category = QStringLiteral("dev");
            t.safety = SafetyLevel::Moderate;
            t.defaultSelected = false;
            t.paths = {dc.path};
            t.bytes = dc.bytes;
            t.itemCount = 1;
            targets.append(t);
        }
    }

    // ---- Junk and leftovers: moved to the Trash, never deleted outright ----
    if (!(cancel && cancel->load(std::memory_order_relaxed))) {
        const PathGuard guard(home);
        const auto junk = JunkScanner::scan(home, guard, QDateTime::currentDateTime(), cancel);
        struct JunkSpec {
            QString kind;
            QString title;
            QString subtitle;
            SafetyLevel safety;
            bool defSel;
        };
        const QList<JunkSpec> specs = {
            {QStringLiteral("partial"), i18nc("clean target", "Unfinished downloads"),
             i18nc("clean subtitle", "Files ending in .part or .crdownload that were not touched for 3 days or more."), SafetyLevel::Safe, true},
            {QStringLiteral("osjunk"), i18nc("clean target", "Files left by macOS and Windows"),
             i18nc("clean subtitle", ".DS_Store, Thumbs.db, desktop.ini and __MACOSX folders that came in copies and zip files."), SafetyLevel::Safe, true},
            {QStringLiteral("crash"), i18nc("clean target", "Crash leftovers of programs"),
             i18nc("clean subtitle", "Core dumps and crash logs (hs_err_pid, npm-debug.log) older than 7 days."), SafetyLevel::Safe, true},
            {QStringLiteral("editor"), i18nc("clean target", "Backup and swap files of editors"),
             i18nc("clean subtitle", "Files ending in ~ and .swp or .kate-swp left by editors. Check that none holds unsaved work."), SafetyLevel::Moderate, false},
        };
        for (const JunkSpec &spec : specs) {
            const QList<JunkFile> files = junk.value(spec.kind);
            if (files.isEmpty()) {
                continue;
            }
            CleanTarget t;
            t.id = QStringLiteral("junk_") + spec.kind;
            t.title = spec.title;
            t.subtitle = spec.subtitle;
            t.category = QStringLiteral("junk");
            t.safety = spec.safety;
            t.defaultSelected = spec.defSel;
            t.useTrash = true;
            t.removeEntries = true;
            for (const JunkFile &jf : files) {
                t.paths << jf.path;
                t.bytes += jf.bytes;
            }
            t.itemCount = files.size();
            targets.append(t);
        }

        const InstalledIndex installed = InstalledIndex::collect();
        for (const LeftoverDir &l : JunkScanner::findLeftovers(home, installed, guard, 14, 100 * 1024, cancel)) {
            CleanTarget t;
            t.id = QStringLiteral("leftover_") + QString::number(qHash(l.path));
            t.title = i18nc("clean target", "Leftovers of %1", l.appName);
            t.subtitle = l.flatpak
                ? i18ncp("clean subtitle", "Data of a Flatpak app that is no longer installed. Unchanged for %1 day · %2",
                         "Data of a Flatpak app that is no longer installed. Unchanged for %1 days · %2", l.ageDays, l.path)
                : i18ncp("clean subtitle", "No installed program has this name. Unchanged for %1 day · %2",
                         "No installed program has this name. Unchanged for %1 days · %2", l.ageDays, l.path);
            t.category = QStringLiteral("leftover");
            t.safety = l.flatpak ? SafetyLevel::Moderate : SafetyLevel::Caution;
            t.defaultSelected = false;
            t.useTrash = true;
            t.removeEntries = true;
            t.paths = {l.path};
            t.bytes = l.bytes;
            t.itemCount = 1;
            targets.append(t);
        }
    }

    // ---- Level 2 (Orphans & Packages) ----
    const QString orphansOut = runCmd(QStringLiteral("pacman"), {QStringLiteral("-Qtdq")});
    const QStringList orphans = orphansOut.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (!orphans.isEmpty()) {
        CleanTarget t;
        t.id = QStringLiteral("pacman_orphans");
        t.title = i18nc("clean target", "Orphaned packages (%1)", orphans.size());
        t.subtitle = orphans.join(QStringLiteral(", "));
        t.category = QStringLiteral("system");
        t.safety = SafetyLevel::Caution;
        t.requiresRoot = true;
        t.defaultSelected = false;
        t.itemCount = orphans.size();
        t.commandTag = QStringLiteral("remove_pacman_orphans");
        targets.append(t);
    }

    return targets;
}

CleanResult CleanEngine::execute(const QList<CleanTarget> &targets,
                                 const QStringList &selectedIds,
                                 bool createBtrfsSnapshot,
                                 bool dryRun,
                                 const std::function<void(const QString &)> &logCb)
{
    CleanResult res;
    res.dryRun = dryRun;
    const QString home = QDir::homePath();
    auto appendLog = [&](const QString &line) {
        res.log += line + QLatin1Char('\n');
        if (logCb) {
            logCb(line);
        }
    };
    const auto sizeText = [](qint64 bytes) {
        return QLocale().formattedDataSize(qMax<qint64>(0, bytes));
    };

    QStringList rootCmds;
    const bool wantSnapshot = createBtrfsSnapshot && !QStandardPaths::findExecutable(QStringLiteral("snapper")).isEmpty()
        && QFileInfo::exists(QStringLiteral("/etc/snapper/configs/root"));

    QList<CleanTarget> chosen;
    for (const CleanTarget &t : targets) {
        if (selectedIds.contains(t.id)) {
            chosen.append(t);
        }
    }
    if (chosen.isEmpty()) {
        res.ok = true;
        appendLog(i18nc("clean log", "Nothing selected to clean."));
        return res;
    }
    if (dryRun) {
        appendLog(i18nc("clean log", "Simulation: nothing below was changed."));
    }

    // 1) Root actions first, in ONE authorization. The optional "pre-clean"
    //    snapshot is the first command; if it fails, or the user cancels the
    //    password dialog, nothing at all is deleted.
    qint64 expectedRootFreed = 0;
    for (const CleanTarget &t : chosen) {
        if (!t.requiresRoot) {
            continue;
        }
        if (t.commandTag == QLatin1String("clean_coredumps")) {
            rootCmds << QStringLiteral("rm -rf /var/lib/systemd/coredump/*");
            expectedRootFreed += t.bytes;
        } else if (t.commandTag == QLatin1String("vacuum_journal_50m")) {
            rootCmds << QStringLiteral("journalctl --vacuum-size=50M");
            expectedRootFreed += t.bytes;
        } else if (t.commandTag == QLatin1String("paccache_ruk0")) {
            rootCmds << QStringLiteral("paccache -ruk0");
            expectedRootFreed += t.bytes;
        } else if (t.commandTag == QLatin1String("paccache_rk2")) {
            // "keep 1" removes a superset; run only that one when both are chosen.
            const bool keep1Chosen = std::any_of(chosen.cbegin(), chosen.cend(), [](const CleanTarget &c) {
                return c.commandTag == QLatin1String("paccache_rk1");
            });
            if (!keep1Chosen) {
                rootCmds << QStringLiteral("paccache -rk2");
            }
            expectedRootFreed += t.bytes;
        } else if (t.commandTag == QLatin1String("paccache_rk1")) {
            rootCmds << QStringLiteral("paccache -rk1");
            expectedRootFreed += t.bytes;
        } else if (t.commandTag == QLatin1String("remove_pacman_orphans")) {
            rootCmds << QStringLiteral("orphans=$(pacman -Qtdq || true); [ -n \"$orphans\" ] && pacman -Rns --noconfirm $orphans || true");
        }
    }

    if (wantSnapshot && !rootCmds.isEmpty()) {
        rootCmds.prepend(QStringLiteral("snapper -c root create --description \"KTune pre-clean\" --cleanup-algorithm number || { echo KTUNE_SNAPSHOT_FAILED; exit 3; }"));
    }
    if (!rootCmds.isEmpty() && dryRun) {
        appendLog(i18nc("clean log", "Would run as administrator (after asking for your password):"));
        for (const QString &cmd : std::as_const(rootCmds)) {
            appendLog(QStringLiteral("  # ") + cmd);
        }
        res.freedBytes += expectedRootFreed;
        for (const CleanTarget &t : chosen) {
            if (t.requiresRoot) {
                ++res.removedTargets;
            }
        }
    } else if (!rootCmds.isEmpty()) {
        const QString script = rootCmds.join(QLatin1Char('\n'));
        appendLog(i18nc("clean log", "Asking for administrator authorization for system cleanup…"));
        const PrivilegedResult pr = PrivilegeExec::runRootScript(script, i18nc("sudo", "Clean system caches, logs and packages"), 180000);
        if (pr.cancelled) {
            res.aborted = true;
            res.ok = false;
            appendLog(pr.output);
            appendLog(i18nc("clean log", "Nothing was cleaned."));
            res.errors << pr.output;
            return res;
        }
        if (pr.output.contains(QLatin1String("KTUNE_SNAPSHOT_FAILED"))) {
            res.ok = false;
            appendLog(i18nc("clean log", "Snapshot failed; nothing was cleaned.\n%1", pr.output));
            res.errors << i18nc("clean error", "Could not create the pre-clean snapshot.");
            return res;
        }
        if (wantSnapshot) {
            res.snapshotCreated = QStringLiteral("KTune pre-clean");
        }
        if (!pr.ok) {
            res.ok = false;
            if (!pr.output.isEmpty()) {
                appendLog(pr.output);
            }
            res.errors << i18nc("clean error", "System cleanup failed (exit code %1).", pr.exitCode);
        } else {
            if (!pr.output.isEmpty()) {
                appendLog(pr.output);
            }
            res.freedBytes += expectedRootFreed;
            for (const CleanTarget &t : chosen) {
                if (t.requiresRoot) {
                    ++res.removedTargets;
                }
            }
        }
    }

    // 2) User-space items, only after the root step succeeded or was not needed.
    //    Every path is checked again right before it is touched: the scan may
    //    be old, and a program may have opened the file since.
    const PathGuard guard(home);
    QStringList manifest;
    for (const CleanTarget &t : chosen) {
        if (t.requiresRoot) {
            continue;
        }
        if (t.commandTag == QLatin1String("flatpak_unused")) {
            if (dryRun) {
                appendLog(i18nc("clean log", "Would run: %1", QStringLiteral("flatpak uninstall --unused -y")));
            } else {
                appendLog(QStringLiteral("→ flatpak uninstall --unused -y"));
                appendLog(runCmd(QStringLiteral("flatpak"), {QStringLiteral("uninstall"), QStringLiteral("--unused"), QStringLiteral("-y")}, 60000));
            }
            ++res.removedTargets;
            continue;
        }
        const bool isArtifact = t.id.startsWith(QLatin1String("artifact_"));
        for (const QString &p : t.paths) {
            const QFileInfo fi(p);
            if (!fi.exists() && !fi.isSymLink()) {
                continue; // already gone
            }
            const bool toTrash = t.useTrash || p.contains(QStringLiteral("/Downloads/"));
            const bool wholeEntry = t.removeEntries || isArtifact || toTrash;
            if (t.useTrash) {
                const PathVerdict v = guard.classify(p);
                if (v.risk == PathRisk::Protected || !p.startsWith(home + QLatin1Char('/'))) {
                    ++res.skipped;
                    appendLog(i18nc("clean log", "Skipped %1: %2", p, v.reason));
                    continue;
                }
            } else if (!isSafeCleanPath(p, home)) {
                res.errors << i18nc("clean error", "Safety block prevented removing: %1", p);
                continue;
            }
            QString proc;
            if (wholeEntry && (guard.isOpen(p, &proc) || (fi.isDir() && guard.hasOpenFileUnder(p, &proc)))) {
                ++res.skipped;
                appendLog(i18nc("clean log", "Skipped %1: in use by %2.", p, proc));
                continue;
            }
            const qint64 before = fi.isSymLink() ? 0 : DiskScanner::directorySize(p);
            if (dryRun) {
                if (toTrash) {
                    appendLog(i18nc("clean log", "Would move to the Trash: %1 (%2)", p, sizeText(before)));
                    res.trashedBytes += before;
                    ++res.movedToTrash;
                } else {
                    appendLog(wholeEntry ? i18nc("clean log", "Would delete: %1 (%2)", p, sizeText(before))
                                         : i18nc("clean log", "Would empty: %1 (%2)", p, sizeText(before)));
                    res.freedBytes += before;
                }
                continue;
            }
            if (toTrash) {
                QString trashOut;
                if (QFile::moveToTrash(p, &trashOut)) {
                    res.trashedBytes += before;
                    ++res.movedToTrash;
                    manifest << QStringLiteral("trash\t") + p;
                    appendLog(i18nc("clean log", "Moved to Trash: %1", p));
                } else {
                    res.errors << i18nc("clean error", "Failed to move to Trash: %1", p);
                }
            } else if (wholeEntry) {
                if (removeEntrySafely(p, home, res.errors)) {
                    res.freedBytes += before;
                    manifest << QStringLiteral("deleted\t") + p;
                    appendLog(i18nc("clean log", "Deleted: %1 (%2)", p, sizeText(before)));
                }
            } else if (removeContentsSafely(p, home, res.errors)) {
                const qint64 after = DiskScanner::directorySize(p);
                res.freedBytes += qMax<qint64>(0, before - after);
                manifest << QStringLiteral("emptied\t") + p;
                appendLog(i18nc("clean log", "Cleaned cache contents: %1", p));
            }
        }
        ++res.removedTargets;
    }

    if (!dryRun && !manifest.isEmpty()) {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/ktune/clean-logs");
        QDir().mkpath(dir);
        const QString path = dir + QLatin1Char('/') + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss")) + QStringLiteral(".log");
        QSaveFile f(path);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            f.write(manifest.join(QLatin1Char('\n')).toUtf8() + "\n\n" + res.log.toUtf8());
            if (f.commit()) {
                res.manifestPath = path;
                appendLog(i18nc("clean log", "The list of what was removed was saved to %1", path));
            }
        }
    }

    if (!res.errors.isEmpty()) {
        res.ok = false;
    }
    return res;
}

} // namespace KTune
