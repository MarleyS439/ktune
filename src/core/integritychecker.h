// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "types.h"

#include <atomic>
#include <QList>
#include <QString>

namespace KTune
{

class IntegrityChecker
{
public:
    static QList<BrokenEntry> scanUserIntegrity(const std::atomic_bool *cancel = nullptr);
    static QList<PackageIntegrityIssue> checkPackagesPacmanQk(const std::atomic_bool *cancel = nullptr);

    // Pure helpers for unit tests
    static bool isDesktopExecMissing(const QString &execLine, QString *resolvedBinOut = nullptr);
    static QList<BrokenEntry> findBrokenSymlinks(const QString &dirPath, int maxDepth = 4, const std::atomic_bool *cancel = nullptr);
    static QList<PackageIntegrityIssue> parsePacmanQkOutput(const QString &output);
};

} // namespace KTune
