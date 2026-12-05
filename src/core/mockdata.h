// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "types.h"

namespace KTune
{

class MockData
{
public:
    static SystemSnapshot systemSnapshot();
    static NetworkSnapshot networkSnapshot();
    static QList<CleanTarget> cleanTargets();
    static QList<ProcessEntry> processes();
    static QList<BrokenEntry> brokenEntries();
    static QList<StartupItem> startupItems();
    // Disk usage and duplicates, so --mock never scans the real home folder.
    static QString home() { return QStringLiteral("/home/user"); }
    static QList<DiskConsumer> topConsumers();
    static QList<DiskConsumer> oldDownloads();
    static QList<DiskConsumer> devArtifacts();
    static QList<DuplicateGroup> duplicateGroups();
};

} // namespace KTune
