// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "diskscanner.h"
#include "pathguard.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QStorageInfo>

#include <algorithm>
#include <sys/stat.h>

namespace KTune
{

namespace
{

bool isExcludedSystemRoot(const QString &path)
{
    static const QStringList prefixes = {
        QStringLiteral("/proc"),
        QStringLiteral("/sys"),
        QStringLiteral("/dev"),
        QStringLiteral("/run"),
        QStringLiteral("/tmp/.mount_"),
    };
    for (const QString &p : prefixes) {
        if (path == p || path.startsWith(p + QLatin1Char('/')) || path.startsWith(p)) {
            return true;
        }
    }
    return false;
}

quint64 deviceIdForPath(const QString &path)
{
    struct stat st {};
    if (::lstat(QFile::encodeName(path).constData(), &st) == 0) {
        return quint64(st.st_dev);
    }
    return 0;
}

QString homeTrashDir()
{
    return QDir::homePath() + QStringLiteral("/.local/share/Trash");
}

bool isUnder(const QString &path, const QString &dir)
{
    return path == dir || path.startsWith(dir + QLatin1Char('/'));
}

QByteArray partialFileHash(const QString &filePath, qint64 fileSize)
{
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    QCryptographicHash h(QCryptographicHash::Blake2b_256);
    h.addData(QByteArray::number(fileSize));
    constexpr qint64 kChunk = 8192;
    h.addData(f.read(kChunk));
    if (fileSize > kChunk * 2) {
        if (f.seek(fileSize - kChunk)) {
            h.addData(f.read(kChunk));
        }
    }
    return h.result().toHex();
}

int ageInDays(const QDateTime &when, const QDateTime &now)
{
    return when.isValid() ? qMax(0, int(when.daysTo(now))) : 0;
}

// Folders that only hold installed or generated files: never compared for duplicates.
bool isGeneratedDirName(const QString &name)
{
    static const QSet<QString> kNames = {
        QStringLiteral(".git"), QStringLiteral(".hg"), QStringLiteral(".svn"), QStringLiteral("node_modules"),
        QStringLiteral("__pycache__"), QStringLiteral(".venv"), QStringLiteral(".tox"), QStringLiteral(".mypy_cache"),
        QStringLiteral(".pytest_cache"), QStringLiteral(".ruff_cache"), QStringLiteral("site-packages"), QStringLiteral(".gradle"),
    };
    return kNames.contains(name);
}

} // namespace

qint64 DiskScanner::directorySize(const QString &path, int *itemCount, const std::atomic_bool *cancel)
{
    if (itemCount) {
        *itemCount = 0;
    }
    const QFileInfo rootFi(path);
    if (!rootFi.exists() || rootFi.isSymLink()) {
        return 0;
    }
    if (rootFi.isFile()) {
        if (itemCount) {
            *itemCount = 1;
        }
        return rootFi.size();
    }

    qint64 total = 0;
    int count = 0;
    QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            break;
        }
        it.next();
        const QFileInfo fi = it.fileInfo();
        if (!fi.isSymLink() && fi.isFile()) {
            total += fi.size();
            ++count;
        }
    }
    if (itemCount) {
        *itemCount = count;
    }
    return total;
}

DirStats DiskScanner::directoryStats(const QString &path, const std::atomic_bool *cancel)
{
    DirStats st;
    const QFileInfo rootFi(path);
    if (!rootFi.exists() || rootFi.isSymLink()) {
        return st;
    }
    st.newest = rootFi.lastModified();
    if (rootFi.isFile()) {
        st.bytes = rootFi.size();
        st.files = 1;
        return st;
    }
    QDirIterator it(path, QDir::Files | QDir::Dirs | QDir::Hidden | QDir::NoSymLinks | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            break;
        }
        it.next();
        const QFileInfo fi = it.fileInfo();
        if (fi.isSymLink()) {
            continue;
        }
        const QDateTime m = fi.lastModified();
        if (m > st.newest) {
            st.newest = m;
        }
        if (fi.isFile()) {
            st.bytes += fi.size();
            ++st.files;
        }
    }
    return st;
}

QList<DiskConsumer> DiskScanner::scanTopConsumers(const QString &rootPath,
                                                  int maxResults,
                                                  qint64 minFileBytes,
                                                  const std::atomic_bool *cancel)
{
    QList<DiskConsumer> out;
    const QFileInfo rootFi(rootPath);
    if (!rootFi.exists() || !rootFi.isDir() || isExcludedSystemRoot(rootPath)) {
        return out;
    }

    const quint64 rootDev = deviceIdForPath(rootPath);
    // What is already in the Trash is not something to delete again.
    const QString trash = homeTrashDir();
    const QDateTime now = QDateTime::currentDateTime();
    QHash<QString, qint64> topDirSizes;

    // Aggregate top-level child directory weights plus collect large individual files
    const QDir rootDir(rootPath);
    const QFileInfoList topEntries = rootDir.entryInfoList(QDir::Dirs | QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo &entry : topEntries) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            break;
        }
        const QString abs = entry.absoluteFilePath();
        if (isExcludedSystemRoot(abs) || entry.isSymLink() || isUnder(abs, trash)) {
            continue;
        }
        if (rootDev != 0 && deviceIdForPath(abs) != rootDev) {
            continue;
        }
        if (entry.isDir()) {
            // Skip FUSE / cloud mountpoints inside $HOME if crossing devices
            qint64 dirTotal = 0;
            QList<QString> stack{abs};
            while (!stack.isEmpty()) {
                if (cancel && cancel->load(std::memory_order_relaxed)) {
                    break;
                }
                const QString cur = stack.takeLast();
                if (rootDev != 0 && deviceIdForPath(cur) != rootDev) {
                    continue;
                }
                const QDir d(cur);
                const QFileInfoList children = d.entryInfoList(QDir::Dirs | QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks);
                for (const QFileInfo &c : children) {
                    if (c.isSymLink()) {
                        continue;
                    }
                    if (c.isDir()) {
                        const QString cAbs = c.absoluteFilePath();
                        if (!isExcludedSystemRoot(cAbs) && !isUnder(cAbs, trash)) {
                            stack.append(cAbs);
                        }
                    } else if (c.isFile()) {
                        const qint64 sz = c.size();
                        dirTotal += sz;
                        if (sz >= minFileBytes) {
                            DiskConsumer dc;
                            dc.path = c.absoluteFilePath();
                            dc.name = c.fileName();
                            dc.bytes = sz;
                            dc.isDir = false;
                            dc.lastModified = c.lastModified();
                            dc.ageDays = ageInDays(c.lastModified(), now);
                            dc.kind = QStringLiteral("file");
                            out.append(dc);
                        }
                    }
                }
            }
            if (dirTotal >= minFileBytes) {
                topDirSizes.insert(abs, dirTotal);
            }
        } else if (entry.isFile() && entry.size() >= minFileBytes) {
            DiskConsumer dc;
            dc.path = abs;
            dc.name = entry.fileName();
            dc.bytes = entry.size();
            dc.isDir = false;
            dc.lastModified = entry.lastModified();
            dc.ageDays = ageInDays(entry.lastModified(), now);
            dc.kind = QStringLiteral("file");
            out.append(dc);
        }
    }

    for (auto it = topDirSizes.cbegin(); it != topDirSizes.cend(); ++it) {
        const QFileInfo fi(it.key());
        DiskConsumer dc;
        dc.path = it.key();
        dc.name = fi.fileName();
        dc.bytes = it.value();
        dc.isDir = true;
        dc.lastModified = fi.lastModified();
        dc.ageDays = ageInDays(fi.lastModified(), now);
        dc.kind = QStringLiteral("dir");
        out.append(dc);
    }

    std::sort(out.begin(), out.end(), [](const DiskConsumer &a, const DiskConsumer &b) {
        return a.bytes > b.bytes;
    });
    if (out.size() > maxResults) {
        out.resize(maxResults);
    }
    return out;
}

bool DiskScanner::isDevArtifactDirName(const QString &name)
{
    static const QSet<QString> kNames = {
        QStringLiteral("node_modules"), QStringLiteral("target"),       QStringLiteral("build"),
        QStringLiteral(".gradle"),      QStringLiteral(".venv"),        QStringLiteral("venv"),
        QStringLiteral("__pycache__"),  QStringLiteral(".pytest_cache"), QStringLiteral(".mypy_cache"),
        QStringLiteral(".ruff_cache"),  QStringLiteral(".tox"),         QStringLiteral("dist"),
    };
    return kNames.contains(name) || name.startsWith(QStringLiteral("cmake-build-"));
}

bool DiskScanner::parentMatchesArtifact(const QString &artifactName, const QString &parentDir)
{
    const QDir p(parentDir);
    const auto hasAny = [&p](std::initializer_list<const char *> names) {
        for (const char *n : names) {
            if (p.exists(QLatin1String(n))) {
                return true;
            }
        }
        return false;
    };
    const QString &n = artifactName;
    if (n == QLatin1String("__pycache__") || n == QLatin1String(".pytest_cache") || n == QLatin1String(".mypy_cache")
        || n == QLatin1String(".ruff_cache") || n == QLatin1String(".tox")) {
        return true; // only ever generated
    }
    if (n == QLatin1String(".venv") || n == QLatin1String("venv")) {
        return QFileInfo::exists(p.filePath(n) + QStringLiteral("/pyvenv.cfg"));
    }
    if (n == QLatin1String("node_modules")) {
        return hasAny({"package.json"});
    }
    if (n == QLatin1String("target")) {
        return hasAny({"Cargo.toml", "pom.xml", "build.sbt", "project.clj"});
    }
    if (n == QLatin1String(".gradle")) {
        return hasAny({"build.gradle", "build.gradle.kts", "settings.gradle", "settings.gradle.kts", "gradlew"});
    }
    if (n == QLatin1String("build")) {
        return hasAny({"CMakeLists.txt", "build.gradle", "build.gradle.kts", "settings.gradle", "settings.gradle.kts", "package.json",
                       "meson.build", "setup.py", "pyproject.toml", "configure.ac", "Makefile.am"});
    }
    if (n == QLatin1String("dist")) {
        return hasAny({"package.json", "setup.py", "pyproject.toml", "setup.cfg"});
    }
    if (n.startsWith(QLatin1String("cmake-build-"))) {
        return hasAny({"CMakeLists.txt"});
    }
    return false;
}

bool DiskScanner::gitTracksSomethingIn(const QString &path)
{
    QString root = QFileInfo(path).absolutePath();
    while (root.size() > 1 && !QFileInfo::exists(root + QStringLiteral("/.git"))) {
        root = QFileInfo(root).absolutePath();
    }
    if (root.size() <= 1 || QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty()) {
        return false;
    }
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    p.setProcessEnvironment(env);
    p.start(QStringLiteral("git"), {QStringLiteral("-C"), root, QStringLiteral("ls-files"), QStringLiteral("--cached"), QStringLiteral("--"),
                                    QDir(root).relativeFilePath(path)});
    if (!p.waitForFinished(4000)) {
        p.kill();
        p.waitForFinished(200);
        return true; // unknown: keep it
    }
    return p.exitCode() == 0 && !p.readAllStandardOutput().trimmed().isEmpty();
}

bool DiskScanner::isProjectDir(const QString &dir)
{
    const QDir d(dir);
    for (const char *marker : {".git", "package.json", "Cargo.toml", "CMakeLists.txt", "pom.xml", "build.gradle", "build.gradle.kts",
                               "settings.gradle", "settings.gradle.kts", "pyproject.toml", "setup.py", "go.mod", "composer.json",
                               "Makefile", "meson.build", "main.tf", ".terraform"}) {
        if (d.exists(QLatin1String(marker))) {
            return true;
        }
    }
    return false;
}

QList<DiskConsumer> DiskScanner::scanInactiveDevArtifacts(const QString &searchRoot,
                                                          int minAgeDays,
                                                          qint64 minBytes,
                                                          const std::atomic_bool *cancel)
{
    QList<DiskConsumer> out;
    const QFileInfo rootFi(searchRoot);
    if (!rootFi.exists() || !rootFi.isDir()) {
        return out;
    }

    const QDateTime now = QDateTime::currentDateTime();
    const quint64 rootDev = deviceIdForPath(searchRoot);
    QList<QPair<QString, int>> stack{{searchRoot, 0}};

    while (!stack.isEmpty()) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            break;
        }
        const auto [cur, depth] = stack.takeLast();
        if (depth > 6) {
            continue;
        }
        const QDir d(cur);
        const QFileInfoList subdirs = d.entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo &sd : subdirs) {
            if (cancel && cancel->load(std::memory_order_relaxed)) {
                break;
            }
            const QString name = sd.fileName();
            const QString abs = sd.absoluteFilePath();
            if (name == QLatin1String(".git") || name.startsWith(QLatin1String(".snapshot")) || sd.isSymLink()) {
                continue;
            }
            if (rootDev != 0 && deviceIdForPath(abs) != rootDev) {
                continue;
            }
            if (PathGuard::isBackupRepoDir(abs) || PathGuard::isEncryptedVaultDir(abs)) {
                continue;
            }
            if (isDevArtifactDirName(name)) {
                // A folder called "build" or "dist" may be source code: it only
                // counts when the parent is a project of the matching kind and
                // Git (when there is a repository) does not track it.
                if (!parentMatchesArtifact(name, cur) || gitTracksSomethingIn(abs)) {
                    stack.append({abs, depth + 1});
                    continue;
                }
                // The folder's own date misses changes deep inside it.
                const DirStats st = directoryStats(abs, cancel);
                const int age = ageInDays(st.newest, now);
                if (age < minAgeDays || st.bytes < minBytes) {
                    continue;
                }
                const QDir parentDir(cur);
                DiskConsumer dc;
                dc.path = abs;
                dc.name = parentDir.dirName() + QLatin1Char('/') + name;
                dc.bytes = st.bytes;
                dc.isDir = true;
                dc.lastModified = st.newest;
                dc.ageDays = age;
                dc.kind = (name == QLatin1String(".venv") || name == QLatin1String("venv")) ? QStringLiteral("python-env")
                                                                                            : QStringLiteral("dev-artifact");
                out.append(dc);
                continue;
            }
            stack.append({abs, depth + 1});
        }
    }

    std::sort(out.begin(), out.end(), [](const DiskConsumer &a, const DiskConsumer &b) {
        return a.bytes > b.bytes;
    });
    return out;
}

QList<DiskConsumer> DiskScanner::scanOldDownloads(const QString &downloadsPath,
                                                  int minAgeDays,
                                                  qint64 minBytes,
                                                  const std::atomic_bool *cancel)
{
    QList<DiskConsumer> out;
    const QDir dir(downloadsPath);
    if (!dir.exists()) {
        return out;
    }
    const QDateTime now = QDateTime::currentDateTime();
    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo &fi : entries) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            break;
        }
        // A project folder in Downloads is work in progress, not a download.
        if (fi.isDir() && isProjectDir(fi.absoluteFilePath())) {
            continue;
        }
        const DirStats st = directoryStats(fi.absoluteFilePath(), cancel);
        const int age = ageInDays(st.newest, now);
        if (age < minAgeDays || st.bytes < minBytes) {
            continue;
        }
        DiskConsumer dc;
        dc.path = fi.absoluteFilePath();
        dc.name = fi.fileName();
        dc.bytes = st.bytes;
        dc.isDir = fi.isDir();
        dc.lastModified = st.newest;
        dc.ageDays = age;
        dc.kind = QStringLiteral("old-download");
        out.append(dc);
    }
    std::sort(out.begin(), out.end(), [](const DiskConsumer &a, const DiskConsumer &b) {
        return a.bytes > b.bytes;
    });
    return out;
}

QByteArray DiskScanner::fileContentHash(const QString &filePath, const std::atomic_bool *cancel)
{
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    QCryptographicHash h(QCryptographicHash::Blake2b_256);
    char buf[65536];
    while (!f.atEnd()) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            return {};
        }
        const qint64 n = f.read(buf, sizeof(buf));
        if (n <= 0) {
            break;
        }
        h.addData(QByteArrayView(buf, n));
    }
    return h.result().toHex();
}

int DiskScanner::duplicateKeepScore(const QString &path, const QString &homeDir)
{
    const QString home = QDir::cleanPath(homeDir.isEmpty() ? QDir::homePath() : homeDir);
    const QString clean = QDir::cleanPath(path);
    const QString lower = clean.toLower();
    const QString name = QFileInfo(clean).fileName().toLower();
    const auto underAny = [&](std::initializer_list<const char *> rels) {
        for (const char *rel : rels) {
            if (lower.startsWith((home + QLatin1Char('/') + QString::fromUtf8(rel)).toLower() + QLatin1Char('/'))) {
                return true;
            }
        }
        return false;
    };

    int score = 0;
    if (underAny({"Downloads", "Transferências", "Baixados", "Descargas", "Téléchargements"})) {
        score += 30;
    }
    if (lower.contains(QLatin1String("/tmp/")) || lower.contains(QLatin1String("/temp/")) || lower.contains(QLatin1String("/.cache/"))) {
        score += 40;
    }
    // "foto (1).jpg", "foto - Copy.jpg", "Cópia de foto.jpg", "foto_copy.jpg", "foto.jpg~", "foto.bak"
    static const QRegularExpression copyRe(QStringLiteral("\\(\\d+\\)|(?:^|[^\\p{L}\\p{N}])(?:copy|cópia|copia|kopie|copie|backup|bak|old)(?:[^\\p{L}\\p{N}]|$)|~$"),
                                           QRegularExpression::UseUnicodePropertiesOption);
    if (copyRe.match(name).hasMatch()) {
        score += 40;
    }
    if (underAny({"Documentos", "Documents", "Imagens", "Pictures", "Música", "Music", "Vídeos", "Videos", "Projetos", "Projects",
                  "Área de trabalho", "Desktop"})) {
        score -= 15;
    }
    score += int(clean.count(QLatin1Char('/')));
    return score;
}

QStringList DiskScanner::orderDuplicateCopies(const QStringList &files, const QString &homeDir)
{
    struct Ranked {
        QString path;
        int score;
        QDateTime modified;
    };
    QList<Ranked> ranked;
    ranked.reserve(files.size());
    for (const QString &f : files) {
        ranked.append({f, duplicateKeepScore(f, homeDir), QFileInfo(f).lastModified()});
    }
    std::stable_sort(ranked.begin(), ranked.end(), [](const Ranked &a, const Ranked &b) {
        if (a.score != b.score) {
            return a.score < b.score;
        }
        if (a.modified != b.modified) {
            return a.modified < b.modified; // the oldest is usually the original
        }
        return a.path < b.path;
    });
    QStringList out;
    for (const Ranked &r : std::as_const(ranked)) {
        out << r.path;
    }
    return out;
}

QList<DuplicateGroup> DiskScanner::scanDuplicates(const QString &rootPath,
                                                  qint64 minFileBytes,
                                                  int maxGroups,
                                                  const std::atomic_bool *cancel)
{
    DuplicateScanOptions opt;
    opt.minFileBytes = minFileBytes;
    opt.maxGroups = maxGroups;
    return scanDuplicates(rootPath, opt, cancel);
}

QList<DuplicateGroup> DiskScanner::scanDuplicates(const QString &rootPath,
                                                  const DuplicateScanOptions &options,
                                                  const std::atomic_bool *cancel)
{
    QList<DuplicateGroup> out;
    const QFileInfo rootFi(rootPath);
    if (!rootFi.exists() || !rootFi.isDir() || isExcludedSystemRoot(rootPath)) {
        return out;
    }

    const QString home = QDir::homePath();
    const quint64 rootDev = deviceIdForPath(rootPath);
    // Programs' installed files look like duplicates but are not the user's to remove.
    QStringList appStores = {
        homeTrashDir(),
        home + QStringLiteral("/.local/share/flatpak"),
        home + QStringLiteral("/.local/share/Steam"),
        home + QStringLiteral("/.steam"),
        home + QStringLiteral("/.var"),
        home + QStringLiteral("/.local/share/plasma-vault"),
        home + QStringLiteral("/Applications"),
    };
    for (const QString &prog : PathGuard::programFolders()) {
        appStores << home + QLatin1Char('/') + prog;
    }
    QHash<qint64, QStringList> bySize;
    QSet<QPair<quint64, quint64>> seenInodes;
    QList<QString> stack{rootPath};
    QDir::Filters filters = QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks;
    if (options.includeHidden) {
        filters |= QDir::Hidden;
    }

    while (!stack.isEmpty()) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            return out;
        }
        const QString cur = stack.takeLast();
        if (rootDev != 0 && deviceIdForPath(cur) != rootDev) {
            continue;
        }
        const QDir d(cur);
        const QFileInfoList entries = d.entryInfoList(filters);
        for (const QFileInfo &fi : entries) {
            const QString name = fi.fileName();
            if (fi.isSymLink()) {
                continue;
            }
            const QString abs = fi.absoluteFilePath();
            if (fi.isDir()) {
                if (isExcludedSystemRoot(abs) || isGeneratedDirName(name) || name == QLatin1String(".cache")) {
                    continue;
                }
                if (std::any_of(appStores.cbegin(), appStores.cend(), [&abs](const QString &s) { return isUnder(abs, s); })) {
                    continue;
                }
                if ((isDevArtifactDirName(name) && parentMatchesArtifact(name, cur)) || PathGuard::isBackupRepoDir(abs)
                    || PathGuard::isEncryptedVaultDir(abs) || PathGuard::isWinePrefixDir(abs)) {
                    continue;
                }
                stack.append(abs);
            } else if (fi.isFile() && fi.size() >= options.minFileBytes) {
                // Hard links share one inode: deleting one frees nothing, so
                // count each inode once.
                struct stat st {};
                if (::stat(QFile::encodeName(abs).constData(), &st) == 0) {
                    const QPair<quint64, quint64> key{quint64(st.st_dev), quint64(st.st_ino)};
                    if (seenInodes.contains(key)) {
                        continue;
                    }
                    seenInodes.insert(key);
                }
                bySize[fi.size()].append(abs);
            }
        }
    }

    QHash<QByteArray, QStringList> byFullHash;
    for (auto it = bySize.cbegin(); it != bySize.cend(); ++it) {
        if (it.value().size() < 2) {
            continue;
        }
        QHash<QByteArray, QStringList> byPartial;
        for (const QString &path : it.value()) {
            if (cancel && cancel->load(std::memory_order_relaxed)) {
                return out;
            }
            const QByteArray pHash = partialFileHash(path, it.key());
            if (!pHash.isEmpty()) {
                byPartial[pHash].append(path);
            }
        }
        for (auto pit = byPartial.cbegin(); pit != byPartial.cend(); ++pit) {
            if (pit.value().size() < 2) {
                continue;
            }
            for (const QString &path : pit.value()) {
                if (cancel && cancel->load(std::memory_order_relaxed)) {
                    return out;
                }
                const QByteArray full = fileContentHash(path, cancel);
                if (!full.isEmpty()) {
                    byFullHash[full].append(path);
                }
            }
        }
    }

    for (auto it = byFullHash.cbegin(); it != byFullHash.cend(); ++it) {
        if (it.value().size() < 2) {
            continue;
        }
        const QStringList ordered = orderDuplicateCopies(it.value(), home);
        const qint64 sz = QFileInfo(ordered.first()).size();
        DuplicateGroup g;
        g.hashHex = QString::fromLatin1(it.key().left(16));
        g.fileSize = sz;
        g.reclaimableBytes = sz * (ordered.size() - 1);
        g.files = ordered;
        out.append(g);
    }

    std::sort(out.begin(), out.end(), [](const DuplicateGroup &a, const DuplicateGroup &b) {
        return a.reclaimableBytes > b.reclaimableBytes;
    });
    if (out.size() > options.maxGroups) {
        out.resize(options.maxGroups);
    }
    return out;
}

} // namespace KTune
