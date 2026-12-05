// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "pathguard.h"

#include <algorithm>

#include <KLocalizedString>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

#include <unistd.h>

namespace KTune
{

namespace
{

bool isUnder(const QString &path, const QString &dir)
{
    return path == dir || path.startsWith(dir + QLatin1Char('/'));
}

QString readSmallFile(const QString &path, qint64 max = 64 * 1024)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QString::fromUtf8(f.read(max));
}

// Folders that sync to a cloud service: deleting there deletes online too.
QStringList detectCloudRoots(const QString &home)
{
    QStringList roots;
    static const QStringList names = {
        QStringLiteral("Yandex.Disk"), QStringLiteral("Nextcloud"), QStringLiteral("ownCloud"),
        QStringLiteral("pCloudDrive"), QStringLiteral("pCloud Drive"), QStringLiteral("Dropbox"),
        QStringLiteral("OneDrive"), QStringLiteral("MEGA"), QStringLiteral("MEGAsync"),
        QStringLiteral("Google Drive"), QStringLiteral("GoogleDrive"), QStringLiteral("Insync"),
        QStringLiteral("Seafile"), QStringLiteral("Tresorit"), QStringLiteral("Sync"),
    };
    for (const QString &n : names) {
        const QString p = home + QLatin1Char('/') + n;
        if (QFileInfo(p).isDir()) {
            roots << p;
        }
    }
    // Nextcloud: "0\Folders\1\localPath=/home/me/Nextcloud/"
    static const QRegularExpression ncRe(QStringLiteral("localPath=(.+)"));
    auto it = ncRe.globalMatch(readSmallFile(home + QStringLiteral("/.config/Nextcloud/nextcloud.cfg")));
    while (it.hasNext()) {
        roots << QDir::cleanPath(it.next().captured(1).trimmed());
    }
    // yandex-disk: dir="/home/me/Yandex.Disk"
    static const QRegularExpression ydRe(QStringLiteral("^dir=\"?([^\"\\n]+)\"?"), QRegularExpression::MultilineOption);
    const auto yd = ydRe.match(readSmallFile(home + QStringLiteral("/.config/yandex-disk/config.cfg")));
    if (yd.hasMatch()) {
        roots << QDir::cleanPath(yd.captured(1).trimmed());
    }
    roots.removeDuplicates();
    roots.removeAll(QDir::cleanPath(home));
    return roots;
}

} // namespace

PathGuard::PathGuard(const QString &homeDir, bool sampleOpenFiles)
    : m_home(QDir::cleanPath(homeDir.isEmpty() ? QDir::homePath() : homeDir))
{
    m_cloudRoots = detectCloudRoots(m_home);

    for (const char *rel : {".local", ".local/share", ".local/state", ".local/bin", ".local/lib", ".config", ".cache", ".var",
                            ".var/app", "Projetos", "Projects", "projects", "Applications"}) {
        m_containers << m_home + QLatin1Char('/') + QLatin1String(rel);
    }
    // The real home is only used for the XDG folders when it is the home being checked.
    if (m_home == QDir::cleanPath(QDir::homePath())) {
        for (const auto loc : {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation, QStandardPaths::DownloadLocation,
                               QStandardPaths::MusicLocation, QStandardPaths::PicturesLocation, QStandardPaths::MoviesLocation,
                               QStandardPaths::TemplatesLocation, QStandardPaths::PublicShareLocation}) {
            const QString p = QDir::cleanPath(QStandardPaths::writableLocation(loc));
            if (!p.isEmpty() && p != m_home) {
                m_containers << p;
            }
        }
    }
    m_containers << m_cloudRoots;

    if (sampleOpenFiles) {
        m_open = sampleOpenFilesNow();
    }
}

QHash<QString, QString> PathGuard::sampleOpenFilesNow()
{
    QHash<QString, QString> open;
    const QDir proc(QStringLiteral("/proc"));
    const uid_t me = ::getuid();
    // Lowest pid first: a file opened by a service and inherited by its
    // children is then reported with the service's name.
    QList<int> pids;
    for (const QString &pidStr : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool isPid = false;
        const int pid = pidStr.toInt(&isPid);
        if (isPid) {
            pids << pid;
        }
    }
    std::sort(pids.begin(), pids.end());
    for (const int pid : std::as_const(pids)) {
        const QString base = QStringLiteral("/proc/") + QString::number(pid);
        if (QFileInfo(base).ownerId() != me) {
            continue; // other users' descriptors are not readable anyway
        }
        const QString comm = readSmallFile(base + QStringLiteral("/comm"), 64).trimmed();
        const auto addTarget = [&](const QString &target) {
            QString t = target;
            if (t.endsWith(QLatin1String(" (deleted)"))) {
                return;
            }
            if (!t.startsWith(QLatin1Char('/')) || t.startsWith(QLatin1String("/dev/")) || t.startsWith(QLatin1String("/proc/"))
                || t.startsWith(QLatin1String("/sys/")) || t.startsWith(QLatin1String("/memfd:"))) {
                return;
            }
            open.try_emplace(QDir::cleanPath(t), comm); // the first opener (lowest pid) is usually the owner
        };
        addTarget(QFile::symLinkTarget(base + QStringLiteral("/exe")));
        const QDir fdDir(base + QStringLiteral("/fd"));
        for (const QString &fd : fdDir.entryList(QDir::System | QDir::Files | QDir::NoDotAndDotDot)) {
            addTarget(QFile::symLinkTarget(fdDir.filePath(fd)));
        }
    }
    return open;
}

bool PathGuard::isOpen(const QString &path, QString *byProcess) const
{
    const auto it = m_open.constFind(QDir::cleanPath(path));
    if (it == m_open.cend()) {
        return false;
    }
    if (byProcess) {
        *byProcess = it.value();
    }
    return true;
}

bool PathGuard::hasOpenFileUnder(const QString &dirPath, QString *byProcess) const
{
    const QString prefix = QDir::cleanPath(dirPath) + QLatin1Char('/');
    for (auto it = m_open.cbegin(); it != m_open.cend(); ++it) {
        if (it.key().startsWith(prefix)) {
            if (byProcess) {
                *byProcess = it.value();
            }
            return true;
        }
    }
    return false;
}

bool PathGuard::isBackupRepoDir(const QString &dir)
{
    const QDir d(dir);
    // git bare repositories and bup (used by Kup) share this layout
    if (d.exists(QStringLiteral("HEAD")) && QFileInfo(d.filePath(QStringLiteral("objects"))).isDir()
        && QFileInfo(d.filePath(QStringLiteral("refs"))).isDir()) {
        return true;
    }
    if (d.exists(QStringLiteral("bupindex"))) {
        return true;
    }
    // borg
    if (readSmallFile(d.filePath(QStringLiteral("README")), 256).startsWith(QLatin1String("This is a Borg Backup repository"))) {
        return true;
    }
    // restic
    if (d.exists(QStringLiteral("config")) && QFileInfo(d.filePath(QStringLiteral("keys"))).isDir()
        && QFileInfo(d.filePath(QStringLiteral("snapshots"))).isDir() && QFileInfo(d.filePath(QStringLiteral("data"))).isDir()) {
        return true;
    }
    return false;
}

bool PathGuard::isEncryptedVaultDir(const QString &dir)
{
    const QDir d(dir);
    return d.exists(QStringLiteral("gocryptfs.conf")) || d.exists(QStringLiteral("cryfs.config")) || d.exists(QStringLiteral(".encfs6.xml"))
        || d.exists(QStringLiteral(".securefs.json"));
}

bool PathGuard::isWinePrefixDir(const QString &dir)
{
    const QDir d(dir);
    return QFileInfo(d.filePath(QStringLiteral("drive_c"))).isDir() && d.exists(QStringLiteral("system.reg"));
}

PathGuard::AncestorKind PathGuard::ancestorKind(const QString &cleanPath) const
{
    // Walks up from the path itself to (excluding) the home folder.
    QString cur = QFileInfo(cleanPath).isDir() ? cleanPath : QFileInfo(cleanPath).absolutePath();
    QStringList visited;
    AncestorKind found = None;
    while (cur.size() > 1 && cur != m_home) {
        const auto cached = m_dirKindCache.constFind(cur);
        if (cached != m_dirKindCache.cend()) {
            found = AncestorKind(cached.value());
            break;
        }
        visited << cur;
        if (isBackupRepoDir(cur)) {
            found = BackupRepo;
            break;
        }
        if (isEncryptedVaultDir(cur)) {
            found = Vault;
            break;
        }
        if (isWinePrefixDir(cur)) {
            found = WinePrefix;
            break;
        }
        cur = QFileInfo(cur).absolutePath();
    }
    for (const QString &v : std::as_const(visited)) {
        m_dirKindCache.insert(v, int(found));
    }
    return found;
}

QString PathGuard::gitWorkTreeOf(const QString &path) const
{
    QString cur = QDir::cleanPath(path);
    if (!QFileInfo(cur).isDir()) {
        cur = QFileInfo(cur).absolutePath();
    }
    QStringList visited;
    QString root;
    while (cur.size() > 1 && cur != m_home) {
        const auto cached = m_gitRootCache.constFind(cur);
        if (cached != m_gitRootCache.cend()) {
            root = cached.value();
            break;
        }
        visited << cur;
        if (QFileInfo::exists(cur + QStringLiteral("/.git"))) {
            root = cur;
            break;
        }
        cur = QFileInfo(cur).absolutePath();
    }
    for (const QString &v : std::as_const(visited)) {
        m_gitRootCache.insert(v, root);
    }
    return root;
}

PathVerdict PathGuard::classify(const QString &path) const
{
    const QString clean = QDir::cleanPath(path);
    const auto block = [](const QString &why) { return PathVerdict{PathRisk::Protected, why}; };
    const auto warn = [](const QString &why) { return PathVerdict{PathRisk::Warn, why}; };

    if (clean.isEmpty() || !clean.startsWith(QLatin1Char('/')) || clean == QLatin1String("/") || clean == m_home) {
        return block(i18nc("path risk", "This is a main folder of the system."));
    }

    const bool inHome = clean.startsWith(m_home + QLatin1Char('/'));
    if (!inHome) {
        // System folders and other users' homes are never KTune's business.
        for (const char *sys : {"/usr", "/etc", "/boot", "/bin", "/sbin", "/lib", "/lib64", "/opt", "/var", "/srv", "/root", "/efi",
                                "/proc", "/sys", "/dev", "/run", "/home"}) {
            if (isUnder(clean, QLatin1String(sys))) {
                return block(i18nc("path risk", "This is a system folder. Remove it with the package manager, not by deleting files."));
            }
        }
    }

    const QStringList segments = clean.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    const QString name = segments.isEmpty() ? QString() : segments.last();

    if (inHome && isUnder(clean, m_home + QStringLiteral("/.local/share/Trash"))) {
        return block(i18nc("path risk", "This is already in the Trash."));
    }
    if (m_containers.contains(clean)) {
        return block(i18nc("path risk", "This is a main folder. Open it and choose what to delete inside it."));
    }
    for (const QString &s : segments) {
        if (s == QLatin1String(".ssh") || s == QLatin1String(".gnupg") || s == QLatin1String(".pki") || s == QLatin1String(".password-store")) {
            return block(i18nc("path risk", "Holds keys or passwords."));
        }
        if (s == QLatin1String(".git") || s == QLatin1String(".hg") || s == QLatin1String(".svn")) {
            return block(i18nc("path risk", "Internal data of a Git repository. Deleting it breaks the project history."));
        }
    }
    if (inHome) {
        if (isUnder(clean, m_home + QStringLiteral("/.local/share/keyrings")) || isUnder(clean, m_home + QStringLiteral("/.local/share/kwalletd"))
            || name == QLatin1String("adbkey") || name == QLatin1String("adbkey.pub")) {
            return block(i18nc("path risk", "Holds keys or passwords."));
        }
        if (isUnder(clean, m_home + QStringLiteral("/.local/share/plasma-vault")) || isUnder(clean, m_home + QStringLiteral("/.Vaults"))) {
            return block(i18nc("path risk", "Encrypted vault. Deleting it destroys everything stored in it."));
        }
        if (isUnder(clean, m_home + QStringLiteral("/.local/share/flatpak"))) {
            return block(i18nc("path risk", "Managed by Flatpak. Uninstall apps in Discover or with \"flatpak uninstall\"."));
        }
    }

    switch (ancestorKind(clean)) {
    case BackupRepo:
        return block(i18nc("path risk", "Part of a backup repository. Deleting files from it corrupts the backups; use the backup program instead."));
    case Vault:
        return block(i18nc("path risk", "Encrypted vault. Deleting it destroys everything stored in it."));
    case WinePrefix:
        return warn(i18nc("path risk", "Wine folder with installed Windows programs. Uninstall them through Wine or the launcher."));
    case None:
        break;
    }

    QString proc;
    if (isOpen(clean, &proc)) {
        return block(i18nc("path risk", "In use by %1 right now.", proc));
    }
    if (QFileInfo(clean).isDir() && !QFileInfo(clean).isSymLink() && hasOpenFileUnder(clean, &proc)) {
        return block(i18nc("path risk", "In use by %1 right now.", proc));
    }

    if (!inHome) {
        return {};
    }

    // Warnings: allowed, with an explanation
    for (const char *rel : {".thunderbird", ".mozilla", ".config/mozilla", ".icedove", ".local/share/akonadi", ".local/share/evolution", ".config/chromium",
                            ".config/google-chrome", ".config/microsoft-edge", ".config/yandex-browser", ".config/BraveSoftware",
                            ".config/vivaldi", ".config/opera"}) {
        if (isUnder(clean, m_home + QLatin1Char('/') + QLatin1String(rel))) {
            return warn(i18nc("path risk", "Part of an e-mail or browser profile. Prefer cleaning it from inside that program."));
        }
    }
    if (isUnder(clean, m_home + QStringLiteral("/.local/share/Steam")) || isUnder(clean, m_home + QStringLiteral("/.steam"))) {
        return warn(i18nc("path risk", "Managed by Steam. Uninstall games through Steam."));
    }
    for (const QString &prog : PathGuard::programFolders()) {
        if (isUnder(clean, m_home + QLatin1Char('/') + prog)) {
            return warn(i18nc("path risk", "Files of a program installed in your home folder. Removing them can break it."));
        }
    }
    if (isUnder(clean, m_home + QStringLiteral("/.local/share/JetBrains/Toolbox"))) {
        return warn(i18nc("path risk", "An IDE installed by JetBrains Toolbox. Uninstall it through the Toolbox."));
    }
    if (isUnder(clean, m_home + QStringLiteral("/.local/share/baloo"))) {
        return warn(i18nc("path risk", "Search index of Baloo. Use \"balooctl6 purge\" to rebuild it."));
    }
    const QString rel = clean.mid(m_home.size() + 1);
    if (rel.startsWith(QLatin1String(".var/app/"))) {
        return warn(i18nc("path risk", "Data of the Flatpak app %1. Deleting it resets the app.", rel.section(QLatin1Char('/'), 2, 2)));
    }
    for (const QString &cloud : m_cloudRoots) {
        if (isUnder(clean, cloud)) {
            return warn(i18nc("path risk", "Synced with the cloud (%1): deleting it here also deletes it online.", QFileInfo(cloud).fileName()));
        }
    }
    const QString repo = gitWorkTreeOf(clean);
    if (!repo.isEmpty()) {
        return warn(i18nc("path risk", "Inside the Git project %1.", QFileInfo(repo).fileName()));
    }
    if (rel.startsWith(QLatin1Char('.'))) {
        return warn(i18nc("path risk", "Inside a hidden folder, where programs keep their settings and data. Moving it can make programs stop working or lose information."));
    }
    if (!rel.contains(QLatin1Char('/')) && QFileInfo(clean).isDir()) {
        return warn(i18nc("path risk", "A whole folder of your home folder."));
    }
    return {};
}

QStringList PathGuard::programFolders()
{
    return {QStringLiteral("SoftMaker"), QStringLiteral("Programas"), QStringLiteral("Programs"), QStringLiteral("AppImages"),
            QStringLiteral("Apps"), QStringLiteral("opt"), QStringLiteral(".wine")};
}

} // namespace KTune
