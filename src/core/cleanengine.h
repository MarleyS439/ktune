// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "types.h"

#include <atomic>
#include <functional>
#include <QDateTime>
#include <QList>
#include <QString>

namespace KTune
{

class CleanEngine
{
public:
    static QList<CleanTarget> scanAll(const std::atomic_bool *cancel = nullptr);

    // With dryRun nothing is changed: the log lists what would be deleted,
    // moved to the Trash or run as administrator.
    static CleanResult execute(const QList<CleanTarget> &targets,
                               const QStringList &selectedIds,
                               bool createBtrfsSnapshot,
                               bool dryRun = false,
                               const std::function<void(const QString &)> &logCb = {});

    // Trash entries split by how long ago they were deleted: the old ones are
    // safe to empty, the recent ones may still be restored. Ids "trash_old"
    // and "trash_recent"; a part with nothing in it is left out.
    static QList<CleanTarget> scanTrash(const QString &trashDir,
                                        int oldAfterDays = 30,
                                        const QDateTime &now = QDateTime::currentDateTime(),
                                        const std::atomic_bool *cancel = nullptr);

    // Guardrail & parsers exposed for unit testing
    static bool isSafeCleanPath(const QString &path, const QString &homeDir = {});
    static qint64 parseJournalDiskUsageBytes(const QString &output);
    static qint64 parsePacCacheDryRunBytes(const QString &output, int *countOut = nullptr);
};

} // namespace KTune
