// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import app.ktune.backend
import "components"

// Answers "what is wrong right now, and how do I fix it?".
Kirigami.ScrollablePage {
    id: page
    title: i18nc("@title", "Overview")

    readonly property var issues: Tune.healthChecks.filter(c => !c.healthy)
    readonly property var passed: Tune.healthChecks.filter(c => c.healthy)
    readonly property bool probing: !Tune.system.fullProbe
    property bool showPassed: false

    // Fullest writable partition (ignores tiny boot/EFI partitions).
    readonly property var worstMount: {
        let worst = null;
        for (const m of Tune.mounts) {
            if (m.mountPoint === "/boot" || m.mountPoint === "/efi" || m.mountPoint.startsWith("/boot/")) {
                continue;
            }
            if (!worst || m.usedPercent > worst.usedPercent) {
                worst = m;
            }
        }
        return worst;
    }

    function categoryLabel(cat) {
        switch (cat) {
        case "storage": return i18nc("check category", "Storage");
        case "performance": return i18nc("check category", "Performance");
        case "boot": return i18nc("check category", "Startup");
        case "system": return i18nc("check category", "System");
        }
        return cat;
    }

    function actionLabel(actionId) {
        return actionId.startsWith("open_") ? i18nc("@action:button", "See Details") : i18nc("@action:button", "Fix");
    }

    actions: [
        Kirigami.Action {
            icon.name: "view-refresh"
            text: i18nc("@action:button", "Check Again")
            enabled: !Tune.busy
            onTriggered: Tune.refreshAll()
        },
        Kirigami.Action {
            icon.name: "edit-clear-all"
            text: i18nc("@action:button", "Quick Clean…")
            enabled: !Tune.busy && Tune.totalReclaimableBytes > 0
            onTriggered: quickCleanDialog.open()
        }
    ]

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing

        // Summary
        Kirigami.Card {
            Layout.fillWidth: true
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Kirigami.Icon {
                    source: page.probing ? "view-refresh" : (page.issues.length === 0 ? "checkmark" : "dialog-warning")
                    color: page.probing ? Kirigami.Theme.textColor
                         : (page.issues.length === 0 ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.neutralTextColor)
                    Layout.preferredWidth: Kirigami.Units.iconSizes.large
                    Layout.preferredHeight: Layout.preferredWidth
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Kirigami.Heading {
                        level: 2
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: page.probing ? i18nc("@info", "Checking your system…")
                            : page.issues.length === 0 ? i18nc("@info", "Everything looks good")
                            : i18ncp("@info", "%1 thing to fix", "%1 things to fix", page.issues.length)
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        opacity: 0.74
                        text: i18nc("@info", "%1 · %2 · on for %3", Tune.system.hostname ?? "", Tune.system.osPrettyName ?? "", Tune.system.uptimeText || "—")
                    }
                }
                ColumnLayout {
                    visible: !page.probing
                    spacing: 0
                    Kirigami.Heading {
                        level: 1
                        Layout.alignment: Qt.AlignRight
                        text: (Tune.system.healthScore ?? 0) + "%"
                        color: (Tune.system.healthScore ?? 0) >= 85 ? Kirigami.Theme.positiveTextColor
                             : (Tune.system.healthScore ?? 0) >= 60 ? Kirigami.Theme.neutralTextColor
                             : Kirigami.Theme.negativeTextColor
                    }
                    QQC2.Label {
                        Layout.alignment: Qt.AlignRight
                        text: i18nc("@label", "system health")
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.74
                    }
                }
            }
        }

        // Four vital signs; each opens the place to act on it.
        GridLayout {
            Layout.fillWidth: true
            columns: page.width >= Kirigami.Units.gridUnit * 50 ? 4 : 2
            columnSpacing: Kirigami.Units.mediumSpacing
            rowSpacing: Kirigami.Units.mediumSpacing

            KpiCard {
                Layout.preferredWidth: 1
                title: i18nc("kpi", "Disk")
                valueText: page.worstMount ? i18nc("kpi", "%1% used", page.worstMount.usedPercent) : "—"
                subtitleText: page.worstMount
                    ? i18nc("kpi", "%1 free on %2 · %3 can be cleaned", page.worstMount.freeText, page.worstMount.mountPoint, Tune.totalReclaimableText)
                    : ""
                iconName: "drive-harddisk"
                progress: page.worstMount ? page.worstMount.ratio : -1
                accentColor: page.worstMount && page.worstMount.usedPercent >= 90 ? Kirigami.Theme.negativeTextColor
                           : page.worstMount && page.worstMount.usedPercent >= 75 ? Kirigami.Theme.neutralTextColor
                           : Kirigami.Theme.positiveTextColor
                clickable: true
                tooltipText: i18nc("@info:tooltip", "Open Storage")
                onActivated: applicationWindow().openSection("storage")
            }

            KpiCard {
                Layout.preferredWidth: 1
                title: i18nc("kpi", "Memory")
                valueText: i18nc("kpi", "%1% used", Math.round((Tune.system.ramRatio ?? 0) * 100))
                subtitleText: i18nc("kpi", "%1 available of %2", Tune.system.ramAvailText || "—", Tune.system.ramTotalText || "—")
                iconName: "memory"
                progress: Tune.system.ramRatio ?? 0
                accentColor: (Tune.system.ramRatio ?? 0) >= 0.9 ? Kirigami.Theme.negativeTextColor
                           : (Tune.system.ramRatio ?? 0) >= 0.75 ? Kirigami.Theme.neutralTextColor
                           : Kirigami.Theme.positiveTextColor
                clickable: true
                tooltipText: i18nc("@info:tooltip", "See which processes use the most memory")
                onActivated: applicationWindow().openSection("performance/processes")
            }

            KpiCard {
                Layout.preferredWidth: 1
                title: i18nc("kpi", "CPU")
                valueText: (Tune.system.cpuTempC ?? 0) > 0 ? "%1 °C".arg(Math.round(Tune.system.cpuTempC)) : i18nc("kpi", "%1 MHz", Tune.system.cpuCurMhz || 0)
                subtitleText: i18nc("kpi", "Power profile: %1", Tune.system.powerProfileText || "—")
                iconName: "speedometer"
                progress: (Tune.system.cpuTempC ?? 0) > 0 ? Math.min(1, Tune.system.cpuTempC / 100) : -1
                accentColor: (Tune.system.cpuTempC ?? 0) >= 90 ? Kirigami.Theme.negativeTextColor
                           : (Tune.system.cpuTempC ?? 0) >= 80 ? Kirigami.Theme.neutralTextColor
                           : Kirigami.Theme.positiveTextColor
                clickable: true
                tooltipText: i18nc("@info:tooltip", "Open performance tuning")
                onActivated: applicationWindow().openSection("performance")
            }

            KpiCard {
                Layout.preferredWidth: 1
                title: i18nc("kpi", "Startup")
                valueText: (Tune.system.bootTotalSecs ?? 0) > 0 ? Tune.system.bootTotalText : "—"
                subtitleText: (Tune.system.bootTotalSecs ?? 0) > 0 ? i18nc("kpi", "Duration of the last boot") : i18nc("kpi", "Boot time not available")
                iconName: "system-run-symbolic"
                progress: (Tune.system.bootTotalSecs ?? 0) > 0 ? Math.min(1, Tune.system.bootTotalSecs / 60) : -1
                accentColor: (Tune.system.bootTotalSecs ?? 0) > 30 ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.positiveTextColor
                clickable: true
                tooltipText: i18nc("@info:tooltip", "Open startup apps and services")
                onActivated: applicationWindow().openSection("startup")
            }
        }

        // Problems found, each with a direct fix or a link to where to fix it.
        Kirigami.Heading {
            level: 3
            visible: page.issues.length > 0
            text: i18nc("@title", "What to fix")
        }
        Repeater {
            model: page.issues
            Kirigami.AbstractCard {
                required property var modelData
                Layout.fillWidth: true
                contentItem: RowLayout {
                    spacing: Kirigami.Units.mediumSpacing
                    Kirigami.Icon {
                        source: "dialog-warning"
                        color: Kirigami.Theme.neutralTextColor
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Layout.preferredWidth
                        Layout.alignment: Qt.AlignTop
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        RowLayout {
                            Layout.fillWidth: true
                            QQC2.Label { text: modelData.title; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
                            StatusBadge { text: page.categoryLabel(modelData.category) }
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: modelData.statusText
                            color: Kirigami.Theme.neutralTextColor
                            wrapMode: Text.WordWrap
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: modelData.detailText
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            opacity: 0.74
                            wrapMode: Text.WordWrap
                        }
                    }
                    QQC2.Button {
                        visible: modelData.actionable
                        icon.name: modelData.actionId.startsWith("open_") ? "go-next" : "tools-wizard"
                        text: page.actionLabel(modelData.actionId)
                        enabled: !Tune.busy
                        onClicked: Tune.runHealthAction(modelData.actionId)
                    }
                }
            }
        }

        // Checks that passed, collapsed by default.
        QQC2.ToolButton {
            visible: page.passed.length > 0
            icon.name: page.showPassed ? "arrow-up" : "arrow-down"
            text: i18ncp("@action:button", "%1 item is fine", "%1 items are fine", page.passed.length)
            onClicked: page.showPassed = !page.showPassed
        }
        Kirigami.AbstractCard {
            Layout.fillWidth: true
            visible: page.showPassed && page.passed.length > 0
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: page.passed
                    RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon {
                            source: "checkmark"
                            color: Kirigami.Theme.positiveTextColor
                            Layout.preferredWidth: Kirigami.Units.iconSizes.small
                            Layout.preferredHeight: Layout.preferredWidth
                        }
                        QQC2.Label { text: modelData.title; Layout.fillWidth: true; elide: Text.ElideRight }
                        QQC2.Label { text: modelData.statusText; opacity: 0.74; font.pointSize: Kirigami.Theme.smallFont.pointSize }
                    }
                }
            }
        }
    }

    Kirigami.PromptDialog {
        id: quickCleanDialog
        readonly property var targets: Tune.cleanTargets.filter(t => t.safety === 0 && !t.requiresRoot && !t.useTrash)

        title: i18nc("@title:window", "Quick clean")
        subtitle: targets.length === 0
            ? i18nc("@info", "There is nothing to clean without a password. Open Storage to see the other items.")
            : i18nc("@info", "These items are deleted permanently, without asking for a password:\n\n%1\n\nLogins and browser sessions are kept.",
                    targets.map(t => i18nc("item of a list, with its size", "• %1 (%2)", t.title, t.sizeText)).join("\n"))
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                icon.name: "edit-clear-all"
                text: i18nc("@action:button", "Clean")
                enabled: quickCleanDialog.targets.length > 0
                onTriggered: {
                    quickCleanDialog.close();
                    Tune.quickCleanSafeUserOnly();
                }
            }
        ]
    }
}
