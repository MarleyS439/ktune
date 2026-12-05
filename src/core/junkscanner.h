// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "types.h"

#include <atomic>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

namespace KTune
{

class PathGuard;

struct JunkFile {
    QString path;
    qint64 bytes = 0;
    int ageDays = 0;
};

// Folders left behind by programs that are no longer installed.
struct LeftoverDir {
    QString path;
    QString appName;
    qint64 bytes = 0;
    int ageDays = 0;
    bool flatpak = false; // ~/.var/app/<id> of an uninstalled Flatpak: certain
};

// Names of what is installed, to tell a leftover from a folder in use.
struct InstalledIndex {
    QSet<QString> exactNames;   // normalized: lower case, letters and digits only
    QSet<QString> firstTokens;  // first word of each installed name
    QSet<QString> flatpakIds;   // lower case
    QStringList sortedNames;    // normalized, for prefix checks

    static InstalledIndex collect();
    void add(const QString &rawName);
    void finish();
};

class JunkScanner
{
public:
    // Kinds: "partial" (unfinished downloads), "osjunk" (.DS_Store, Thumbs.db…),
    // "editor" (backup and swap files of editors), "crash" (core dumps, JVM crash logs).
    static QHash<QString, QList<JunkFile>> scan(const QString &root,
                                                const PathGuard &guard,
                                                const QDateTime &now = QDateTime::currentDateTime(),
                                                const std::atomic_bool *cancel = nullptr);

    // Empty when the file is not junk (or not old enough to be sure).
    static QString junkKind(const QString &filePath, qint64 size, int ageDays, bool isDir);

    static QList<LeftoverDir> findLeftovers(const QString &home,
                                            const InstalledIndex &installed,
                                            const PathGuard &guard,
                                            int minAgeDays = 14,
                                            qint64 minBytes = 100 * 1024,
                                            const std::atomic_bool *cancel = nullptr);

    static bool looksInstalled(const QString &folderName, const InstalledIndex &installed);
    static QString normalizeName(const QString &name);
    static QStringList nameTokens(const QString &name);
};

} // namespace KTune
