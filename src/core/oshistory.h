// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "optimizer.h"

#include <QJsonObject>
#include <QList>
#include <QString>

namespace KTune
{

struct OsChangeEntry {
    QString id;
    QString timestampIso;
    QString kind;        // "power_profile", "scx", "earlyoom", "wait_online", "wifi_powersave", "vaapi", "baloo", "wifi_dns", "startup_autostart", "startup_user_unit", "startup_system_unit", "swappiness"
    QString title;
    QString summary;
    bool reverted = false;
    QJsonObject rollbackPayload;
};

class OsHistoryManager
{
public:
    static QList<OsChangeEntry> loadEntries();
    static bool saveEntries(const QList<OsChangeEntry> &entries);
    // Text for the history list; also rewords entries saved by older versions.
    static QString displaySummary(const OsChangeEntry &entry);
    static void appendEntry(const OsChangeEntry &entry);

    // Execute reversible changes with automatic pre-change state capture:
    static ActionOutcome applyPowerProfileReversible(const QString &newProfile, const QString &previousProfile);
    static ActionOutcome applyScxReversible(const QString &newSched, const QString &newMode, const QString &prevSched, const QString &prevMode);
    static ActionOutcome applyEarlyOomReversible(bool enable, bool protectWayland, bool prevEnabled, bool prevActive);
    static ActionOutcome applyWaitOnlineReversible(bool enable, bool prevEnabled);
    static ActionOutcome applyWifiPowerSaveReversible(bool disablePowersave, bool prevConfExists);
    static ActionOutcome applyVaapiReversible(bool enable, bool disableAv1InFirefox);
    static ActionOutcome applyBalooReversible();
    static ActionOutcome applyWifiDnsResetReversible(const QString &profileName);
    static ActionOutcome applyStartupToggleReversible(const QString &sourceKind, const QString &filePath, bool enabled, bool prevEnabled, bool prevActive, bool applyNow);
    static ActionOutcome applySwappinessReversible(int newSwappiness, int prevSwappiness);

    // Revert specific entry or all non-reverted entries in reverse chronological order
    static ActionOutcome revertById(const QString &id);
    static ActionOutcome revertAllActive();
};

} // namespace KTune
