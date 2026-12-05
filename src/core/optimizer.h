// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include <QString>
#include <QStringList>

namespace KTune
{

struct ActionOutcome {
    bool ok = false;
    bool cancelled = false;
    QString message;
};

class Optimizer
{
public:
    static ActionOutcome switchScxScheduler(const QString &scheduler, const QString &mode);
    static ActionOutcome setPowerProfile(const QString &profile);
    static ActionOutcome setEarlyOomEnabled(bool enable, bool protectWayland = true);
    static ActionOutcome setWaitOnlineEnabled(bool enable);
    static ActionOutcome setWifiPowerSaveDisabled(bool disablePowersave);
    static ActionOutcome configureUserVaapi(bool enable, bool disableAv1InFirefox = true);
    static ActionOutcome configureBalooExclusions(bool enableExclusions);
    static ActionOutcome createSafetySnapshot(const QString &description = QStringLiteral("KTune snapshot"));

    // "power-saver" -> "Power saver", translated
    static QString powerProfileLabel(const QString &id);

    // Helper for unit testing INI/user.js modifications cleanly
    static QString mergeBalooExclusions(const QString &existingBalooRc);
};

} // namespace KTune
