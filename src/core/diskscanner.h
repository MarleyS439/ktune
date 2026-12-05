// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "types.h"

#include <atomic>
#include <QDateTime>
#include <QList>
#include <QString>

namespace KTune
{

struct DirStats {
    qint64 bytes = 0;
    int files = 0;
    QDateTime newest; // most recent modification of the folder or anything in it
};

struct DuplicateScanOptions {
    qint64 minFileBytes = 1024 * 1024;
    int maxGroups = 60;
    bool includeHidden = false; // hidden folders hold programs' data
};

class DiskScanner
{
public:
    static qint64 directorySize(const QString &path, int *itemCount = nullptr, const std::atomic_bool *cancel = nullptr);
    static DirStats directoryStats(const QString &path, const std::atomic_bool *cancel = nullptr);

    static QList<DiskConsumer> scanTopConsumers(const QString &rootPath,
                                                int maxResults = 30,
                                                qint64 minFileBytes = 25LL * 1024 * 1024,
                                                const std::atomic_bool *cancel = nullptr);

    static QList<DiskConsumer> scanInactiveDevArtifacts(const QString &searchRoot,
                                                        int minAgeDays = 14,
                                                        qint64 minBytes = 5LL * 1024 * 1024,
                                                        const std::atomic_bool *cancel = nullptr);

    static QList<DiskConsumer> scanOldDownloads(const QString &downloadsPath,
                                                int minAgeDays = 60,
                                                qint64 minBytes = 1024 * 1024,
                                                const std::atomic_bool *cancel = nullptr);

    static QList<DuplicateGroup> scanDuplicates(const QString &rootPath,
                                                qint64 minFileBytes = 512 * 1024,
                                                int maxGroups = 60,
                                                const std::atomic_bool *cancel = nullptr);
    static QList<DuplicateGroup> scanDuplicates(const QString &rootPath,
                                                const DuplicateScanOptions &options,
                                                const std::atomic_bool *cancel = nullptr);

    // Full content hash, used again right before a duplicate is removed.
    static QByteArray fileContentHash(const QString &filePath, const std::atomic_bool *cancel = nullptr);

    // Lower is a better copy to keep: not in Downloads or temporary folders,
    // no "(1)" or "copy" in the name, shallower, inside a personal folder.
    static int duplicateKeepScore(const QString &path, const QString &homeDir);
    static QStringList orderDuplicateCopies(const QStringList &files, const QString &homeDir);

    // Build output folders. Only offered when the parent folder is a project of
    // the matching kind and, inside a Git repository, when Git does not track it.
    static bool isDevArtifactDirName(const QString &name);
    static bool parentMatchesArtifact(const QString &artifactName, const QString &parentDir);
    static bool gitTracksSomethingIn(const QString &path);
    static bool isProjectDir(const QString &dir);
};

} // namespace KTune
