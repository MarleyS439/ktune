// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "types.h"

#include <QList>
#include <QString>

namespace KTune
{

class ServiceManager
{
public:
    static QList<StartupItem> listAll(const QList<BootBlameEntry> &blameList = {});

    static bool setAutostartEnabled(const QString &desktopFilePath, bool enabled, QString *errorOut = nullptr);
    static bool setUserUnitState(const QString &unitName, bool enabled, bool startNow, QString *errorOut = nullptr);
    static bool setSystemUnitState(const QString &unitName, bool enabled, bool startNow, QString *errorOut = nullptr);
    static bool restoreSystemUnitState(const QString &unitName, bool enabled, bool active, QString *errorOut = nullptr);

    // Pure helpers for unit tests
    static QString toggleDesktopHiddenIni(const QString &desktopContent, bool enabled);
    static StartupItem parseDesktopEntry(const QString &content, const QString &filePath);
};

} // namespace KTune
