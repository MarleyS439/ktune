// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "types.h"

#include <QString>

namespace KTune
{

class SysProbe
{
public:
    static SystemSnapshot collectFast();
    static SystemSnapshot collect();

    // Rebuilds s.checks and s.healthScore from the snapshot's fields.
    static void buildHealthChecks(SystemSnapshot &s);

    // Pure helpers (unit tested directly)
    static bool parseBootTimeOutput(const QString &text, QString &totalOut, QString &userspaceOut, double &totalSecsOut);
    static QList<BootBlameEntry> parseBootBlameOutput(const QString &text, int limit = 8);
    static QList<FailedUnit> parseFailedUnits(const QString &text, bool userScope);
    // "journalctl -o short" lines; identical messages are merged, newest first.
    static QList<BootLogError> parseBootErrors(const QString &text);
    // "16.2s" -> "16,2 s", "1m 5.0s" -> "1 min 5,0 s" (in the user's locale)
    static QString displayDuration(const QString &raw);
    static bool parseZramMmStat(const QString &line, qint64 &origDataBytes, qint64 &comprDataBytes);
    static bool parseScxCtlGet(const QString &output, QString &schedulerOut, QString &modeOut);
};

} // namespace KTune
