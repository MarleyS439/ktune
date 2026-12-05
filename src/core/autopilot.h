// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include <QString>
#include <QVariantList>

namespace KTune
{

struct AutopilotConfig {
    bool enabled = false;
    int diskWarnPercent = 80;
    bool cleanThumbnails = true;
    bool cleanBrowserCache = true;
    bool cleanPlasmaCache = true;
    bool cleanTrash = false;
};

class Autopilot
{
public:
    static AutopilotConfig loadConfig();
    static bool saveConfig(const AutopilotConfig &cfg);
    static bool setSystemdTimerEnabled(bool enabled, QString *errorOut = nullptr);
    static bool isSystemdTimerActive();

    static QString runMaintenancePass(bool sendNotification = true);
    static QVariantList recentHistory(int limit = 25);
    static void appendHistory(const QString &action, qint64 freedBytes, const QString &details);
};

} // namespace KTune
