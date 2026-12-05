// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "junkscanner.h"
#include "diskscanner.h"
#include "pathguard.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>

#include <algorithm>
#include <sys/stat.h>

namespace KTune
{

namespace
{

constexpr int kMaxFilesPerKind = 2000;

quint64 deviceIdForPath(const QString &path)
{
    struct stat st {};
    if (::lstat(QFile::encodeName(path).constData(), &st) == 0) {
        return quint64(st.st_dev);
    }
    return 0;
}

// A real core dump, not a file that happens to be called "core".
bool isElfCoreFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray head = f.read(18);
    if (head.size() < 18 || !head.startsWith("\x7f" "ELF")) {
        return false;
    }
    const bool littleEndian = head.at(5) == 1;
    const int eType = littleEndian ? (uchar(head.at(16)) | (uchar(head.at(17)) << 8)) : ((uchar(head.at(16)) << 8) | uchar(head.at(17)));
    return eType == 4; // ET_CORE
}

// Folders that belong to the desktop itself, never a leftover.
bool isDesktopInfrastructure(const QString &lower)
{
    static const QSet<QString> exact = {
        QStringLiteral("autostart"), QStringLiteral("menus"), QStringLiteral("gtk-2.0"), QStringLiteral("gtk-3.0"), QStringLiteral("gtk-4.0"),
        QStringLiteral("dconf"), QStringLiteral("pulse"), QStringLiteral("pipewire"), QStringLiteral("wireplumber"), QStringLiteral("systemd"),
        QStringLiteral("environment.d"), QStringLiteral("fontconfig"), QStringLiteral("fonts"), QStringLiteral("icons"), QStringLiteral("themes"),
        QStringLiteral("color-schemes"), QStringLiteral("applications"), QStringLiteral("desktop-directories"), QStringLiteral("mime"),
        QStringLiteral("qtproject"), QStringLiteral("trolltech"), QStringLiteral("xsettingsd"), QStringLiteral("session"),
        QStringLiteral("keyrings"), QStringLiteral("baloo"), QStringLiteral("klipper"), QStringLiteral("kio"), QStringLiteral("sddm"),
        QStringLiteral("ibus"), QStringLiteral("fcitx"), QStringLiteral("fcitx5"), QStringLiteral("gvfs-metadata"), QStringLiteral("tracker"),
        QStringLiteral("tracker3"), QStringLiteral("evolution"), QStringLiteral("trash"), QStringLiteral("libaccounts-glib"),
        QStringLiteral("signond"), QStringLiteral("accounts"), QStringLiteral("local-mail"), QStringLiteral("emoji"), QStringLiteral("data"),
        QStringLiteral("logs"), QStringLiteral("scripts"), QStringLiteral("state"), QStringLiteral("lib"), QStringLiteral("bin"),
        QStringLiteral("share"), QStringLiteral("cache"), QStringLiteral("config"), QStringLiteral("ktune"), QStringLiteral("thumbnails"),
        QStringLiteral("kioexec"), QStringLiteral("flatpak"), QStringLiteral("vulkan"), QStringLiteral("mesa_shader_cache"),
        QStringLiteral("mesa_shader_cache_db"), QStringLiteral("ssh"), QStringLiteral("gnupg"), QStringLiteral("pki"), QStringLiteral("local"),
        QStringLiteral("dbus-1"), QStringLiteral("xdg-desktop-portal"), QStringLiteral("recently-used.xbel"), QStringLiteral("user-places.xbel"),
        QStringLiteral("gtkfilechooser"), QStringLiteral("doc"), QStringLiteral("nautilus"), QStringLiteral("gnome-shell"),
        QStringLiteral("drkonqi"), QStringLiteral("kcrash"), QStringLiteral("Valve Corporation"), QStringLiteral("valve corporation"),
        QStringLiteral("password-store"), QStringLiteral("vaults"), QStringLiteral("cups"), QStringLiteral("sounds"),
    };
    if (exact.contains(lower)) {
        return true;
    }
    static const QStringList prefixes = {
        QStringLiteral("kde"), QStringLiteral("plasma"), QStringLiteral("akonadi"), QStringLiteral("kwin"), QStringLiteral("ksycoca"),
        QStringLiteral("kded"), QStringLiteral("kconf"), QStringLiteral("kservices"), QStringLiteral("knewstuff"), QStringLiteral("knotifications"),
        QStringLiteral("kunifiedpush"), QStringLiteral("kxmlgui"), QStringLiteral("kactivitymanager"), QStringLiteral("kscreen"),
        QStringLiteral("kglobal"), QStringLiteral("kwallet"), QStringLiteral("kpeople"), QStringLiteral("ktexteditor"), QStringLiteral("kcookiejar"),
        QStringLiteral("qtshadercache"), QStringLiteral("event-sound-cache"), QStringLiteral("xdg-"), QStringLiteral("org.kde."),
        QStringLiteral("org.freedesktop."), QStringLiteral("org.gnome."), QStringLiteral("gtk"), QStringLiteral("dbus"), QStringLiteral("mesa"),
        QStringLiteral("nvidia"), QStringLiteral("icedtea"),
    };
    return std::any_of(prefixes.cbegin(), prefixes.cend(), [&lower](const QString &p) { return lower.startsWith(p); });
}

QString runQuiet(const QString &exe, const QStringList &args, int timeoutMs)
{
    if (QStandardPaths::findExecutable(exe).isEmpty()) {
        return {};
    }
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    p.setProcessEnvironment(env);
    p.start(exe, args);
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(200);
        return {};
    }
    return QString::fromUtf8(p.readAllStandardOutput());
}

int ageInDays(const QDateTime &when, const QDateTime &now)
{
    return when.isValid() ? qMax(0, int(when.daysTo(now))) : 0;
}

} // namespace

QString JunkScanner::normalizeName(const QString &name)
{
    QString out;
    const QString folded = name.normalized(QString::NormalizationForm_D).toLower();
    out.reserve(folded.size());
    for (const QChar c : folded) {
        if ((c >= QLatin1Char('a') && c <= QLatin1Char('z')) || (c >= QLatin1Char('0') && c <= QLatin1Char('9'))) {
            out.append(c);
        }
    }
    return out;
}

QStringList JunkScanner::nameTokens(const QString &name)
{
    static const QSet<QString> generic = {
        QStringLiteral("org"), QStringLiteral("com"), QStringLiteral("io"), QStringLiteral("net"), QStringLiteral("dev"),
        QStringLiteral("github"), QStringLiteral("gitlab"), QStringLiteral("app"), QStringLiteral("apps"), QStringLiteral("desktop"),
        QStringLiteral("bin"), QStringLiteral("the"), QStringLiteral("linux"), QStringLiteral("x86"), QStringLiteral("x64"),
        QStringLiteral("amd64"), QStringLiteral("appimage"), QStringLiteral("local"), QStringLiteral("share"), QStringLiteral("config"),
        QStringLiteral("data"), QStringLiteral("cache"), QStringLiteral("kde"), QStringLiteral("gnome"), QStringLiteral("x86_64"),
    };
    static const QRegularExpression splitRe(QStringLiteral("[^a-z0-9]+"));
    QStringList out;
    const QString folded = name.normalized(QString::NormalizationForm_D).toLower();
    for (const QString &t : folded.split(splitRe, Qt::SkipEmptyParts)) {
        bool allDigits = true;
        for (const QChar c : t) {
            allDigits = allDigits && c.isDigit();
        }
        if (t.size() >= 2 && !allDigits && !generic.contains(t)) {
            out << t;
        }
    }
    return out;
}

void InstalledIndex::add(const QString &rawName)
{
    const QString raw = rawName.trimmed();
    if (raw.isEmpty()) {
        return;
    }
    const QString n = JunkScanner::normalizeName(raw);
    if (n.size() >= 2) {
        exactNames.insert(n);
    }
    const QStringList toks = JunkScanner::nameTokens(raw);
    if (!toks.isEmpty()) {
        firstTokens.insert(toks.first());
    }
    // org.example.App: the last part is the program's name
    if (raw.count(QLatin1Char('.')) >= 2) {
        const QString last = raw.section(QLatin1Char('.'), -1);
        const QString nl = JunkScanner::normalizeName(last);
        if (nl.size() >= 2) {
            exactNames.insert(nl);
        }
        const QStringList lt = JunkScanner::nameTokens(last);
        if (!lt.isEmpty()) {
            firstTokens.insert(lt.first());
        }
    }
}

void InstalledIndex::finish()
{
    sortedNames = QStringList(exactNames.cbegin(), exactNames.cend());
    std::sort(sortedNames.begin(), sortedNames.end());
}

InstalledIndex InstalledIndex::collect()
{
    InstalledIndex idx;
    const QString home = QDir::homePath();

    for (const QString &pkg : runQuiet(QStringLiteral("pacman"), {QStringLiteral("-Qq")}, 8000).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        idx.add(pkg);
    }

    for (const QString &dir : qEnvironmentVariable("PATH").split(QLatin1Char(':'), Qt::SkipEmptyParts)) {
        for (const QString &exe : QDir(dir).entryList(QDir::Files | QDir::Executable | QDir::NoDotAndDotDot)) {
            idx.add(exe);
        }
    }

    const QStringList desktopDirs = {
        QStringLiteral("/usr/share/applications"),
        QStringLiteral("/usr/local/share/applications"),
        home + QStringLiteral("/.local/share/applications"),
        QStringLiteral("/var/lib/flatpak/exports/share/applications"),
        home + QStringLiteral("/.local/share/flatpak/exports/share/applications"),
    };
    static const QRegularExpression execRe(QStringLiteral("^Exec=(?:env\\s+\\S+=\\S+\\s+)*\"?([^\"\\s]+)"), QRegularExpression::MultilineOption);
    static const QRegularExpression wmRe(QStringLiteral("^StartupWMClass=(.+)$"), QRegularExpression::MultilineOption);
    static const QRegularExpression nameRe(QStringLiteral("^Name=(.+)$"), QRegularExpression::MultilineOption);
    for (const QString &dir : desktopDirs) {
        const QDir d(dir);
        for (const QString &file : d.entryList({QStringLiteral("*.desktop")}, QDir::Files)) {
            idx.add(file.chopped(8));
            QFile f(d.filePath(file));
            if (!f.open(QIODevice::ReadOnly)) {
                continue;
            }
            const QString content = QString::fromUtf8(f.read(16 * 1024));
            if (const auto m = execRe.match(content); m.hasMatch()) {
                idx.add(QFileInfo(m.captured(1)).fileName());
            }
            if (const auto m = wmRe.match(content); m.hasMatch()) {
                idx.add(m.captured(1));
            }
            if (const auto m = nameRe.match(content); m.hasMatch()) {
                idx.add(m.captured(1));
            }
        }
    }

    for (const QString &dir : {QStringLiteral("/var/lib/flatpak/app"), home + QStringLiteral("/.local/share/flatpak/app")}) {
        for (const QString &id : QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            idx.flatpakIds.insert(id.toLower());
            idx.add(id);
        }
    }

    for (const QString &dir : {home + QStringLiteral("/Applications"), home + QStringLiteral("/Apps"), home + QStringLiteral("/AppImages"),
                               home + QStringLiteral("/.local/bin"), home + QStringLiteral("/Programas")}) {
        for (const QString &file : QDir(dir).entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
            idx.add(file);
        }
    }

    idx.finish();
    return idx;
}

bool JunkScanner::looksInstalled(const QString &folderName, const InstalledIndex &installed)
{
    QString name = folderName;
    while (name.startsWith(QLatin1Char('.'))) {
        name.remove(0, 1);
    }
    const QString lower = name.toLower();
    if (lower.isEmpty() || isDesktopInfrastructure(lower) || installed.flatpakIds.contains(lower)) {
        return true;
    }
    QString n = normalizeName(name);
    // Folders whose name is not the program's: they belong to any of these.
    static const QHash<QString, QStringList> owners = {
        {QStringLiteral("phishingurl"), {QStringLiteral("akonadi"), QStringLiteral("kmail"), QStringLiteral("kdepimaddons")}},
        {QStringLiteral("githubcopilot"), {QStringLiteral("neovim"), QStringLiteral("nvim"), QStringLiteral("vim"), QStringLiteral("zed"),
                                           QStringLiteral("code"), QStringLiteral("codium"), QStringLiteral("kate")}},
        {QStringLiteral("gervill"), {QStringLiteral("java")}},
        {QStringLiteral("java"), {QStringLiteral("java")}},
        {QStringLiteral("swt"), {QStringLiteral("java")}},
        {QStringLiteral("m2"), {QStringLiteral("java"), QStringLiteral("mvn")}},
        {QStringLiteral("npm"), {QStringLiteral("node"), QStringLiteral("nodejs")}},
        {QStringLiteral("nvm"), {QStringLiteral("node"), QStringLiteral("nodejs")}},
        {QStringLiteral("pki"), {}},
    };
    if (const auto it = owners.constFind(n); it != owners.cend()) {
        return it->isEmpty() || std::any_of(it->cbegin(), it->cend(), [&installed](const QString &o) { return installed.exactNames.contains(o); });
    }
    if (n.size() < 3 || installed.exactNames.contains(n)) {
        return true; // too short to judge, or an exact match
    }
    if (lower.count(QLatin1Char('.')) >= 2) {
        const QString last = normalizeName(lower.section(QLatin1Char('.'), -1));
        if (last.size() < 3 || installed.exactNames.contains(last)) {
            return true;
        }
        n = last;
    }
    const QStringList toks = nameTokens(name);
    if (toks.isEmpty() || installed.firstTokens.contains(toks.first())) {
        return true;
    }
    // "jetbrains" and "jetbrains-toolbox", "piper" and "piper-tts"
    for (const QString &inst : installed.sortedNames) {
        if ((n.size() >= 4 && inst.startsWith(n)) || (inst.size() >= 4 && n.startsWith(inst))) {
            return true;
        }
    }
    return false;
}

QString JunkScanner::junkKind(const QString &filePath, qint64 size, int ageDays, bool isDir)
{
    const QString name = QFileInfo(filePath).fileName();
    const QString lower = name.toLower();
    if (isDir) {
        return name == QLatin1String("__MACOSX") ? QStringLiteral("osjunk") : QString();
    }
    // Left by macOS and Windows; never needed on Linux
    if (lower == QLatin1String(".ds_store") || lower == QLatin1String("thumbs.db") || lower == QLatin1String("ehthumbs.db")
        || lower == QLatin1String("desktop.ini")) {
        return QStringLiteral("osjunk");
    }
    if (name.startsWith(QLatin1String("._")) && size <= 8192) {
        // AppleDouble metadata starts with 00 05 16 07; anything else is a real file.
        QFile f(filePath);
        if (f.open(QIODevice::ReadOnly) && f.read(4) == QByteArray::fromHex("00051607")) {
            return QStringLiteral("osjunk");
        }
        return {};
    }
    // Unfinished downloads that nobody resumed
    static const QRegularExpression partialRe(QStringLiteral("\\.(part|crdownload|partial|download|opdownload|aria2)$"));
    if (ageDays >= 3 && partialRe.match(lower).hasMatch()) {
        return QStringLiteral("partial");
    }
    // Backup and swap files of editors (vim, Kate, emacs, gedit)
    static const QRegularExpression swapRe(QStringLiteral("^\\..+\\.sw[a-p]$"));
    if (ageDays >= 2 && (name.endsWith(QLatin1Char('~')) || swapRe.match(name).hasMatch() || lower.endsWith(QLatin1String(".kate-swp")))) {
        return QStringLiteral("editor");
    }
    // Crash leftovers
    static const QRegularExpression crashRe(QStringLiteral(
        "^(core(\\.\\d+)?|hs_err_pid\\d+\\.log|replay_pid\\d+\\.log|java_pid\\d+\\.hprof|npm-debug\\.log(\\..+)?|yarn-error\\.log|\\.xsession-errors\\.old)$"));
    if (ageDays >= 7 && crashRe.match(name).hasMatch()) {
        return QStringLiteral("crash");
    }
    return {};
}

QHash<QString, QList<JunkFile>> JunkScanner::scan(const QString &root, const PathGuard &guard, const QDateTime &now, const std::atomic_bool *cancel)
{
    QHash<QString, QList<JunkFile>> out;
    if (!QFileInfo(root).isDir()) {
        return out;
    }
    const QString trash = QDir::homePath() + QStringLiteral("/.local/share/Trash");
    const quint64 rootDev = deviceIdForPath(root);
    QSet<QString> programDirs;
    for (const QString &prog : PathGuard::programFolders()) {
        programDirs.insert(guard.home() + QLatin1Char('/') + prog);
    }
    programDirs.insert(guard.home() + QStringLiteral("/Applications"));
    QList<QPair<QString, int>> stack{{root, 0}};

    const auto addJunk = [&](const QString &kind, const QString &path, qint64 bytes, int age) {
        QList<JunkFile> &list = out[kind];
        if (list.size() >= kMaxFilesPerKind) {
            return;
        }
        if (guard.classify(path).risk == PathRisk::Protected) {
            return; // in use, inside a backup repository, etc.
        }
        list.append({path, bytes, age});
    };

    while (!stack.isEmpty()) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            break;
        }
        const auto [cur, depth] = stack.takeLast();
        if (depth > 10) {
            continue;
        }
        const QFileInfoList entries = QDir(cur).entryInfoList(QDir::Files | QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo &fi : entries) {
            if (fi.isSymLink()) {
                continue;
            }
            const QString abs = fi.absoluteFilePath();
            const QString name = fi.fileName();
            const int age = ageInDays(fi.lastModified(), now);
            if (fi.isDir()) {
                // Hidden folders are programs' data: their files are not junk.
                if (name.startsWith(QLatin1Char('.')) || abs == trash || name == QLatin1String("node_modules")
                    || name == QLatin1String("site-packages") || name == QLatin1String("venv")) {
                    continue;
                }
                if ((rootDev != 0 && deviceIdForPath(abs) != rootDev) || programDirs.contains(abs)) {
                    continue; // installed programs keep whatever files they ship
                }
                if (PathGuard::isBackupRepoDir(abs) || PathGuard::isEncryptedVaultDir(abs) || PathGuard::isWinePrefixDir(abs)
                    || (DiskScanner::isDevArtifactDirName(name) && DiskScanner::parentMatchesArtifact(name, cur))) {
                    continue;
                }
                if (junkKind(abs, 0, age, true) == QLatin1String("osjunk")) {
                    addJunk(QStringLiteral("osjunk"), abs, DiskScanner::directorySize(abs, nullptr, cancel), age);
                    continue;
                }
                stack.append({abs, depth + 1});
                continue;
            }
            const QString kind = junkKind(abs, fi.size(), age, false);
            if (kind.isEmpty()) {
                continue;
            }
            if (kind == QLatin1String("crash") && name.startsWith(QLatin1String("core")) && !isElfCoreFile(abs)) {
                continue;
            }
            addJunk(kind, abs, fi.size(), age);
        }
    }
    return out;
}

QList<LeftoverDir> JunkScanner::findLeftovers(const QString &home,
                                              const InstalledIndex &installed,
                                              const PathGuard &guard,
                                              int minAgeDays,
                                              qint64 minBytes,
                                              const std::atomic_bool *cancel)
{
    QList<LeftoverDir> out;
    const QDateTime now = QDateTime::currentDateTime();
    const QString varApp = home + QStringLiteral("/.var/app");
    const QStringList roots = {home + QStringLiteral("/.config"), home + QStringLiteral("/.local/share"), home + QStringLiteral("/.cache"), home,
                               varApp};
    static const QSet<QString> homeContainers = {QStringLiteral(".local"), QStringLiteral(".config"), QStringLiteral(".cache"),
                                                 QStringLiteral(".var")};

    for (const QString &root : roots) {
        for (const QFileInfo &fi : QDir(root).entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
            if (cancel && cancel->load(std::memory_order_relaxed)) {
                return out;
            }
            if (fi.isSymLink()) {
                continue;
            }
            const QString name = fi.fileName();
            const bool isFlatpakData = root == varApp;
            if (isFlatpakData) {
                if (installed.flatpakIds.contains(name.toLower())) {
                    continue;
                }
            } else {
                if (root == home && (!name.startsWith(QLatin1Char('.')) || homeContainers.contains(name))) {
                    continue;
                }
                if (looksInstalled(name, installed)) {
                    continue;
                }
            }
            const DirStats st = DiskScanner::directoryStats(fi.absoluteFilePath(), cancel);
            const int age = ageInDays(st.newest, now);
            if (st.bytes < minBytes || age < minAgeDays) {
                continue;
            }
            if (guard.classify(fi.absoluteFilePath()).risk == PathRisk::Protected) {
                continue;
            }
            LeftoverDir l;
            l.path = fi.absoluteFilePath();
            l.appName = name.startsWith(QLatin1Char('.')) ? name.mid(1) : name;
            l.bytes = st.bytes;
            l.ageDays = age;
            l.flatpak = isFlatpakData;
            out.append(l);
        }
    }
    std::sort(out.begin(), out.end(), [](const LeftoverDir &a, const LeftoverDir &b) {
        return a.bytes > b.bytes;
    });
    return out;
}

} // namespace KTune
