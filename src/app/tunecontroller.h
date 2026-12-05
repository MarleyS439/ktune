// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "autopilot.h"
#include "boostmanager.h"
#include "cleanengine.h"
#include "diskscanner.h"
#include "integritychecker.h"
#include "mockdata.h"
#include "netprobe.h"
#include "optimizer.h"
#include "oshistory.h"
#include "processmonitor.h"
#include "servicemanager.h"
#include "sysprobe.h"

#include <atomic>
#include <memory>
#include <QFutureWatcher>
#include <QObject>
#include <QThreadPool>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class TuneController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool mockMode READ mockMode CONSTANT)
    // The "sample data" notices are hidden while capturing documentation screenshots.
    Q_PROPERTY(bool showMockNotice READ showMockNotice CONSTANT)
    Q_PROPERTY(QString busyMessage READ busyMessage NOTIFY busyChanged)
    // Only scans can be cancelled; system changes always run to the end.
    Q_PROPERTY(bool busyCancellable READ busyCancellable NOTIFY busyChanged)

    Q_PROPERTY(QVariantMap system READ system NOTIFY systemChanged)
    Q_PROPERTY(QVariantMap memoryBreakdown READ memoryBreakdown NOTIFY systemChanged)
    Q_PROPERTY(QVariantList physicalDisks READ physicalDisks NOTIFY systemChanged)
    Q_PROPERTY(QVariantList mounts READ mounts NOTIFY systemChanged)
    Q_PROPERTY(QVariantList bootBlame READ bootBlame NOTIFY systemChanged)
    Q_PROPERTY(QVariantList healthChecks READ healthChecks NOTIFY systemChanged)
    Q_PROPERTY(QVariantList sensors READ sensors NOTIFY systemChanged)
    Q_PROPERTY(QVariantList vaapiCodecs READ vaapiCodecs NOTIFY systemChanged)
    Q_PROPERTY(QVariantList pciDevices READ pciDevices NOTIFY systemChanged)
    Q_PROPERTY(QVariantList usbDevices READ usbDevices NOTIFY systemChanged)
    Q_PROPERTY(QVariantList failedUnits READ failedUnits NOTIFY systemChanged)
    Q_PROPERTY(QVariantList bootErrors READ bootErrors NOTIFY systemChanged)

    Q_PROPERTY(QVariantMap network READ network NOTIFY networkChanged)
    Q_PROPERTY(QVariantList wifiProfiles READ wifiProfiles NOTIFY networkChanged)
    Q_PROPERTY(QVariantList listeningPorts READ listeningPorts NOTIFY networkChanged)
    Q_PROPERTY(QVariantMap connectivityResult READ connectivityResult NOTIFY connectivityChanged)

    Q_PROPERTY(QVariantList processes READ processes NOTIFY processesChanged)
    Q_PROPERTY(QVariantMap processTotals READ processTotals NOTIFY processesChanged)
    // While true the process list refreshes by itself every liveIntervalMs.
    Q_PROPERTY(bool liveProcesses READ liveProcesses WRITE setLiveProcesses NOTIFY liveProcessesChanged)
    Q_PROPERTY(int liveIntervalMs READ liveIntervalMs WRITE setLiveIntervalMs NOTIFY liveProcessesChanged)
    Q_PROPERTY(QVariantList brokenEntries READ brokenEntries NOTIFY integrityChanged)
    Q_PROPERTY(QVariantList packageIssues READ packageIssues NOTIFY integrityChanged)
    // Tell "nothing found" apart from "not checked yet".
    Q_PROPERTY(bool integrityScanned MEMBER m_integrityScanned NOTIFY integrityChanged)
    Q_PROPERTY(bool packagesChecked MEMBER m_packagesChecked NOTIFY integrityChanged)
    Q_PROPERTY(bool analyzerScanned MEMBER m_analyzerScanned NOTIFY analyzerChanged)
    Q_PROPERTY(bool duplicatesScanned MEMBER m_duplicatesScanned NOTIFY duplicatesChanged)

    Q_PROPERTY(QVariantList boostProfiles READ boostProfiles NOTIFY boostChanged)
    Q_PROPERTY(QVariantMap boostRollback READ boostRollback NOTIFY boostChanged)

    Q_PROPERTY(QVariantList cleanTargets READ cleanTargets NOTIFY cleanTargetsChanged)
    Q_PROPERTY(qint64 selectedCleanBytes READ selectedCleanBytes NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedCleanText READ selectedCleanText NOTIFY selectionChanged)
    Q_PROPERTY(bool selectedRequiresRoot READ selectedRequiresRoot NOTIFY selectionChanged)
    Q_PROPERTY(qint64 totalReclaimableBytes READ totalReclaimableBytes NOTIFY cleanTargetsChanged)
    Q_PROPERTY(QString totalReclaimableText READ totalReclaimableText NOTIFY cleanTargetsChanged)
    Q_PROPERTY(QVariantList selectedIds READ selectedIds NOTIFY selectionChanged)

    Q_PROPERTY(QVariantList topConsumers READ topConsumers NOTIFY analyzerChanged)
    Q_PROPERTY(QVariantList oldDownloads READ oldDownloads NOTIFY analyzerChanged)
    Q_PROPERTY(QVariantList devArtifacts READ devArtifacts NOTIFY analyzerChanged)
    Q_PROPERTY(QVariantList duplicateGroups READ duplicateGroups NOTIFY duplicatesChanged)

    Q_PROPERTY(QVariantList startupItems READ startupItems NOTIFY startupChanged)
    Q_PROPERTY(QVariantMap autopilotConfig READ autopilotConfig NOTIFY autopilotChanged)
    Q_PROPERTY(QVariantList actionHistory READ actionHistory NOTIFY autopilotChanged)
    Q_PROPERTY(QVariantList osHistory READ osHistory NOTIFY osHistoryChanged)
    Q_PROPERTY(int osActiveChangeCount READ osActiveChangeCount NOTIFY osHistoryChanged)
    Q_PROPERTY(QString lastBannerMessage READ lastBannerMessage NOTIFY bannerChanged)
    Q_PROPERTY(QString lastBannerType READ lastBannerType NOTIFY bannerChanged) // "positive", "information", "warning", "error"

public:
    explicit TuneController(bool autoScan = true, bool mockMode = false, QObject *parent = nullptr);
    ~TuneController() override;

    bool busy() const { return m_busy; }
    bool mockMode() const { return m_mockMode; }
    bool showMockNotice() const { return m_mockMode && qEnvironmentVariableIsEmpty("KTUNE_SCREENSHOT"); }
    QString busyMessage() const { return m_busyMessage; }
    bool busyCancellable() const { return m_busyCancellable; }

    QVariantMap system() const { return m_systemMap; }
    QVariantMap memoryBreakdown() const { return m_memBreakdownMap; }
    QVariantList physicalDisks() const { return m_physicalDisksList; }
    QVariantList mounts() const { return m_mountsList; }
    QVariantList bootBlame() const { return m_bootBlameList; }
    QVariantList healthChecks() const { return m_healthChecksList; }
    QVariantList sensors() const { return m_sensorsList; }
    QVariantList vaapiCodecs() const { return m_vaapiCodecsList; }
    QVariantList pciDevices() const { return m_pciList; }
    QVariantList usbDevices() const { return m_usbList; }
    QVariantList failedUnits() const { return m_failedUnitsList; }
    QVariantList bootErrors() const { return m_bootErrorsList; }

    QVariantMap network() const { return m_networkMap; }
    QVariantList wifiProfiles() const { return m_wifiProfilesList; }
    QVariantList listeningPorts() const { return m_listeningPortsList; }
    QVariantMap connectivityResult() const { return m_connectivityMap; }

    QVariantList processes() const { return m_processesList; }
    QVariantMap processTotals() const { return m_processTotals; }
    bool liveProcesses() const { return m_liveProcesses; }
    void setLiveProcesses(bool on);
    int liveIntervalMs() const { return m_liveIntervalMs; }
    void setLiveIntervalMs(int ms);
    QVariantList brokenEntries() const { return m_brokenList; }
    QVariantList packageIssues() const { return m_pkgIssuesList; }

    QVariantList boostProfiles() const { return m_boostProfilesList; }
    QVariantMap boostRollback() const { return m_boostRollbackMap; }

    QVariantList cleanTargets() const { return m_cleanList; }
    qint64 selectedCleanBytes() const;
    QString selectedCleanText() const;
    bool selectedRequiresRoot() const;
    qint64 totalReclaimableBytes() const { return m_totalReclaimableBytes; }
    QString totalReclaimableText() const;
    QVariantList selectedIds() const;

    QVariantList topConsumers() const { return m_topConsumers; }
    QVariantList oldDownloads() const { return m_oldDownloads; }
    QVariantList devArtifacts() const { return m_devArtifacts; }
    QVariantList duplicateGroups() const { return m_duplicateGroups; }

    QVariantList startupItems() const { return m_startupList; }
    QVariantMap autopilotConfig() const { return m_autopilotMap; }
    QVariantList actionHistory() const { return m_historyList; }
    QVariantList osHistory() const { return m_osHistoryList; }
    int osActiveChangeCount() const { return m_osActiveChangeCount; }
    QString lastBannerMessage() const { return m_lastBannerMsg; }
    QString lastBannerType() const { return m_lastBannerType; }

    Q_INVOKABLE void refreshAll();
    Q_INVOKABLE void refreshSystemOnly();
    Q_INVOKABLE void refreshNetwork();
    Q_INVOKABLE void runConnectivityTest();
    Q_INVOKABLE void resetWifiProfileDns(const QString &profileName);

    Q_INVOKABLE void refreshProcesses(const QString &sortBy = QStringLiteral("rss"));
    Q_INVOKABLE bool terminateProcess(int pid, bool forceKill);
    Q_INVOKABLE void scanIntegrity();
    Q_INVOKABLE void checkPackagesIntegrity();
    Q_INVOKABLE bool removeBrokenEntry(const QString &kind, const QString &path);

    Q_INVOKABLE void applyBoostProfile(const QString &profileId);
    Q_INVOKABLE void rollbackBoost();
    Q_INVOKABLE void revertOsChange(const QString &id);
    Q_INVOKABLE void revertAllOsChanges();
    Q_INVOKABLE void setSwappiness(int value);
    Q_INVOKABLE void quickCleanSafeUserOnly();

    Q_INVOKABLE void scanCleanTargets();
    Q_INVOKABLE void scanAnalyzer(const QString &customRoot = QString());
    Q_INVOKABLE void scanDuplicates(const QString &customRoot = QString(), qint64 minBytes = 1024 * 1024, bool includeHidden = false);
    // items: [{path, keeper}]. Each copy is compared byte for byte with the
    // copy that stays before it goes to the Trash.
    Q_INVOKABLE void trashDuplicates(const QVariantList &items, bool dryRun);
    // {risk: 0 ok, 1 warn, 2 protected, reason}
    Q_INVOKABLE QVariantMap pathRisk(const QString &path) const;
    Q_INVOKABLE void refreshStartup();
    Q_INVOKABLE void cancelScan();
    Q_INVOKABLE void clearBanner();

    Q_INVOKABLE void setTargetSelected(const QString &id, bool selected);
    Q_INVOKABLE void setTargetsSelected(const QStringList &ids, bool selected);
    Q_INVOKABLE void selectSafePreset();
    Q_INVOKABLE void selectDevPreset();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void executeClean(bool createBtrfsSnapshot, bool dryRun = false);

    Q_INVOKABLE bool moveFileToTrash(const QString &path);
    Q_INVOKABLE void revealInFileManager(const QString &path);
    Q_INVOKABLE void openHardwareInfo();

    Q_INVOKABLE void switchScxScheduler(const QString &scheduler, const QString &mode);
    Q_INVOKABLE void setPowerProfile(const QString &profile);
    Q_INVOKABLE void setEarlyOomEnabled(bool enable, bool protectWayland);
    Q_INVOKABLE void setWaitOnlineEnabled(bool enable);
    Q_INVOKABLE void setWifiPowerSaveDisabled(bool disablePowersave);
    Q_INVOKABLE void configureVaapi(bool enable, bool disableAv1InFirefox);
    Q_INVOKABLE void configureBalooExclusions();
    Q_INVOKABLE void createSafetySnapshot(const QString &desc);
    Q_INVOKABLE void runHealthAction(const QString &actionId);

    Q_INVOKABLE void setStartupEnabled(const QString &id, const QString &sourceKind, const QString &filePath, bool enabled, bool applyNow);

    Q_INVOKABLE void updateAutopilot(bool enabled, int diskWarnPercent, bool cleanThumbs, bool cleanBrowser, bool cleanPlasma, bool cleanTrash);
    Q_INVOKABLE void runAutopilotNow();

    Q_INVOKABLE QString formatBytes(qint64 bytes) const;

Q_SIGNALS:
    void busyChanged();
    void systemChanged();
    void networkChanged();
    void connectivityChanged();
    void processesChanged();
    void integrityChanged();
    void boostChanged();
    void cleanTargetsChanged();
    void selectionChanged();
    void analyzerChanged();
    void duplicatesChanged();
    void startupChanged();
    void autopilotChanged();
    void osHistoryChanged();
    void bannerChanged();
    void cleanFinished(bool ok, const QString &summary, const QString &log, bool dryRun);
    void liveProcessesChanged();
    void navigateRequested(const QString &sectionId);

private:
    void setBusy(bool b, const QString &msg = {}, bool cancellable = false);
    void finishScan(); // setBusy(false) plus a note when the user cancelled
    void showBanner(const QString &msg, const QString &type = QStringLiteral("positive"));
    void showSimulated(const QString &what);
    // Uses successText instead of the raw command output when the action worked.
    void showOutcome(const KTune::ActionOutcome &r, const QString &successText = {});
    void selectUpTo(KTune::SafetyLevel level);
    void applySystemSnapshot(const KTune::SystemSnapshot &s);
    void applyNetworkSnapshot(const KTune::NetworkSnapshot &n);
    void applyCleanTargets(const QList<KTune::CleanTarget> &targets);
    void applyProcessList(const QList<KTune::ProcessEntry> &procs);
    void applyProcessTotals(const KTune::ProcessTotals &t);
    void pruneDuplicateGroups(const QSet<QString> &gone);
    void applyBrokenList(const QList<KTune::BrokenEntry> &broken);
    void loadBoostState();
    void loadAutopilotState();
    void loadOsHistory();

    bool m_busy = false;
    bool m_mockMode = false;
    QString m_busyMessage;
    bool m_busyCancellable = false;
    std::atomic_bool m_cancel{false};
    QThreadPool m_pool;
    int m_pendingJobs = 0;

    KTune::SystemSnapshot m_lastSys;
    QVariantMap m_systemMap;
    QVariantMap m_memBreakdownMap;
    QVariantList m_physicalDisksList;
    QVariantList m_mountsList;
    QVariantList m_bootBlameList;
    QVariantList m_healthChecksList;
    QVariantList m_sensorsList;
    QVariantList m_vaapiCodecsList;
    QVariantList m_pciList;
    QVariantList m_usbList;
    QVariantList m_failedUnitsList;
    QVariantList m_bootErrorsList;

    QVariantMap m_networkMap;
    QVariantList m_wifiProfilesList;
    QVariantList m_listeningPortsList;
    QVariantMap m_connectivityMap;

    QVariantList m_processesList;
    QVariantMap m_processTotals;
    std::shared_ptr<KTune::ProcessSampler> m_sampler;
    QTimer m_procTimer;
    bool m_procInFlight = false;
    bool m_liveProcesses = false;
    int m_liveIntervalMs = 2000;
    QVariantList m_brokenList;
    QVariantList m_pkgIssuesList;
    bool m_integrityScanned = false;
    bool m_packagesChecked = false;
    bool m_analyzerScanned = false;
    bool m_duplicatesScanned = false;

    QVariantList m_boostProfilesList;
    QVariantMap m_boostRollbackMap;

    QList<KTune::CleanTarget> m_targets;
    QVariantList m_cleanList;
    QSet<QString> m_selectedIds;
    bool m_targetsLoaded = false;
    qint64 m_totalReclaimableBytes = 0;

    QVariantList m_topConsumers;
    QVariantList m_oldDownloads;
    QVariantList m_devArtifacts;
    QVariantList m_duplicateGroups;

    QVariantList m_startupList;
    QVariantMap m_autopilotMap;
    QVariantList m_historyList;
    QVariantList m_osHistoryList;
    int m_osActiveChangeCount = 0;

    QString m_lastBannerMsg;
    QString m_lastBannerType;
};
