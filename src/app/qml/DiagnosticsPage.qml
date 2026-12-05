// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import app.ktune.backend
import "components"
import "components/ListTools.js" as ListTools

// Diagnostics that explain slowness or storage trouble: heat and throttling,
// drives, battery wear, failing services and broken files. The full hardware
// inventory is left to KInfoCenter.
Kirigami.ScrollablePage {
    id: page
    title: i18nc("@title", "System Health")

    // Failed services first, then the errors logged since the boot.
    readonly property var problems: Tune.failedUnits.map(u => ({
            kind: "service",
            title: u.description,
            details: u.userScope ? i18nc("@info", "%1 · service of your user", u.unit) : i18nc("@info", "%1 · system service", u.unit),
            command: (u.userScope ? "journalctl --user -b -u " : "journalctl -b -u ") + u.unit,
            count: 1
        })).concat(Tune.bootErrors.map(e => ({
            kind: "log",
            title: e.source,
            details: i18nc("time · log message", "%1 · %2", e.time, e.message),
            command: "",
            count: e.count
        })))
    readonly property var visibleProblems: problems.filter(p =>
        (problemFilter.category === "all" || p.kind === problemFilter.category)
        && ListTools.matches(problemFilter.query, [p.title, p.details]))
    readonly property var visibleBroken: Tune.brokenEntries.filter(b =>
        (brokenFilter.category === "all" || b.kind === brokenFilter.category)
        && ListTools.matches(brokenFilter.query, [b.path, b.targetOrExec, b.reason]))
    readonly property var visiblePackages: Tune.packageIssues.filter(p =>
        ListTools.matches(packageFilter.query, [p.packageName, p.details]))

    property alias filterBar: problemFilter
    property alias brokenFilterBar: brokenFilter

    actions: [
        Kirigami.Action {
            icon.name: "view-refresh"
            text: i18nc("@action:button", "Refresh")
            enabled: !Tune.busy
            onTriggered: Tune.refreshSystemOnly()
        },
        Kirigami.Action {
            icon.name: "computer-symbolic"
            text: i18nc("@action:button", "All Hardware Details")
            onTriggered: Tune.openHardwareInfo()
        }
    ]

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing

        // What is wrong comes first; the hardware readings follow.
        Kirigami.Card {
            Layout.fillWidth: true
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Heading { level: 3; text: i18nc("@title", "Failed services and errors since the boot") }
                RowLayout {
                    visible: page.problems.length === 0
                    Kirigami.Icon {
                        visible: !!Tune.system.fullProbe
                        source: "checkmark"
                        color: Kirigami.Theme.positiveTextColor
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                    QQC2.Label { text: Tune.system.fullProbe ? i18nc("@info", "No problems found.") : i18nc("@info", "Checking…") }
                }
                FilterBar {
                    id: problemFilter
                    visible: page.problems.length > 0
                    placeholderText: i18nc("@info:placeholder", "Search by service or message…")
                    categories: [
                        { key: "all", label: i18nc("filter", "All"), count: page.problems.length },
                        { key: "service", label: i18nc("filter", "Failed services"), count: Tune.failedUnits.length },
                        { key: "log", label: i18nc("filter", "Logged errors"), count: Tune.bootErrors.length }
                    ]
                    shown: page.visibleProblems.length
                    total: page.problems.length
                }
                Repeater {
                    model: page.visibleProblems.slice(0, moreProblems.limit)
                    ColumnLayout {
                        id: problemRow
                        required property var modelData
                        readonly property bool isService: modelData.kind === "service"
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Separator { Layout.fillWidth: true; opacity: 0.5 }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.mediumSpacing
                            Kirigami.Icon {
                                source: problemRow.isService ? "dialog-error" : "dialog-warning"
                                Layout.alignment: Qt.AlignTop
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Layout.preferredWidth
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: problemRow.modelData.title
                                    textFormat: Text.PlainText
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: problemRow.modelData.details
                                    textFormat: Text.PlainText
                                    font: Kirigami.Theme.smallFont
                                    opacity: 0.8
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 4
                                    elide: Text.ElideRight
                                }
                                Kirigami.SelectableLabel {
                                    Layout.fillWidth: true
                                    visible: problemRow.isService
                                    text: i18nc("@info, %1 is a command", "To see why, run in a terminal: %1", problemRow.modelData.command)
                                    font: Kirigami.Theme.smallFont
                                }
                            }
                            StatusBadge {
                                visible: problemRow.modelData.count > 1
                                text: i18nc("badge, how many times an error repeated", "%1 times", problemRow.modelData.count)
                            }
                        }
                    }
                }
                ShowMoreButton { id: moreProblems; step: 5; total: page.visibleProblems.length }
                NoMatches { filter: problemFilter }
            }
        }

        Kirigami.Card {
            Layout.fillWidth: true
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading { level: 3; text: i18nc("@title", "Broken shortcuts and links"); Layout.fillWidth: true; elide: Text.ElideRight }
                    QQC2.Button {
                        icon.name: "edit-find"
                        text: Tune.integrityScanned ? i18nc("@action:button", "Check Again") : i18nc("@action:button", "Check")
                        enabled: !Tune.busy
                        onClicked: Tune.scanIntegrity()
                    }
                }
                QQC2.Label {
                    visible: Tune.brokenEntries.length === 0
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: Tune.integrityScanned ? i18nc("@info", "No broken shortcuts or links.")
                        : i18nc("@info", "Finds menu entries of programs you removed and links to files that no longer exist.")
                }
                FilterBar {
                    id: brokenFilter
                    visible: Tune.brokenEntries.length > 0
                    primary: false
                    placeholderText: i18nc("@info:placeholder", "Search by name or folder…")
                    categories: [
                        { key: "all", label: i18nc("filter", "All"), count: Tune.brokenEntries.length },
                        { key: "desktop", label: i18nc("filter", "Shortcuts"), count: ListTools.count(Tune.brokenEntries, b => b.kind === "desktop") },
                        { key: "symlink", label: i18nc("filter", "Links"), count: ListTools.count(Tune.brokenEntries, b => b.kind === "symlink") }
                    ]
                    shown: page.visibleBroken.length
                    total: Tune.brokenEntries.length
                }
                Repeater {
                    model: page.visibleBroken.slice(0, moreBroken.limit)
                    ColumnLayout {
                        id: brokenRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Separator { Layout.fillWidth: true; opacity: 0.5 }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.mediumSpacing
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                QQC2.Label { Layout.fillWidth: true; text: brokenRow.modelData.path.split("/").pop(); font.bold: true; elide: Text.ElideMiddle }
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: brokenRow.modelData.path
                                    font: Kirigami.Theme.smallFont
                                    opacity: 0.8
                                    elide: Text.ElideMiddle
                                }
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: brokenRow.modelData.kind === "symlink"
                                        ? i18nc("reason (missing file)", "%1 (%2)", brokenRow.modelData.reason, brokenRow.modelData.targetOrExec)
                                        : brokenRow.modelData.reason
                                    font: Kirigami.Theme.smallFont
                                    color: Kirigami.Theme.neutralTextColor
                                    elide: Text.ElideMiddle
                                }
                            }
                            StatusBadge { text: brokenRow.modelData.kind === "desktop" ? i18nc("badge", "Shortcut") : i18nc("badge", "Link") }
                            QQC2.Button {
                                icon.name: brokenRow.modelData.kind === "desktop" ? "user-trash" : "edit-delete"
                                text: brokenRow.modelData.kind === "desktop" ? i18nc("@action:button", "Move to Trash") : i18nc("@action:button", "Remove Link")
                                enabled: !Tune.busy
                                onClicked: Tune.removeBrokenEntry(brokenRow.modelData.kind, brokenRow.modelData.path)
                            }
                        }
                    }
                }
                ShowMoreButton { id: moreBroken; step: 8; total: page.visibleBroken.length }
                NoMatches { filter: brokenFilter }
            }
        }

        Kirigami.Card {
            Layout.fillWidth: true
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading { level: 3; text: i18nc("@title", "Files of installed packages"); Layout.fillWidth: true; elide: Text.ElideRight }
                    QQC2.Button {
                        icon.name: "package-x-generic"
                        text: Tune.packagesChecked ? i18nc("@action:button", "Check Again") : i18nc("@action:button", "Check")
                        enabled: !Tune.busy
                        onClicked: Tune.checkPackagesIntegrity()
                    }
                }
                QQC2.Label {
                    visible: Tune.packageIssues.length === 0
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: Tune.packagesChecked ? i18nc("@info", "All package files are in place.")
                        : i18nc("@info", "Finds packages with missing files. It takes about a minute.")
                }
                QQC2.Label {
                    visible: Tune.packageIssues.length > 0
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    opacity: 0.8
                    text: i18nc("@info", "Reinstalling a package brings its missing files back.")
                }
                FilterBar {
                    id: packageFilter
                    visible: Tune.packageIssues.length > 0
                    primary: false
                    placeholderText: i18nc("@info:placeholder", "Search by package or file…")
                    shown: page.visiblePackages.length
                    total: Tune.packageIssues.length
                }
                Repeater {
                    model: page.visiblePackages.slice(0, morePackages.limit)
                    ColumnLayout {
                        id: packageRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Separator { Layout.fillWidth: true; opacity: 0.5 }
                        QQC2.Label { text: packageRow.modelData.packageName; font.bold: true }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: packageRow.modelData.details
                            textFormat: Text.PlainText
                            font: Kirigami.Theme.smallFont
                            opacity: 0.8
                            wrapMode: Text.Wrap
                        }
                    }
                }
                ShowMoreButton { id: morePackages; step: 8; total: page.visiblePackages.length }
                NoMatches { filter: packageFilter }
            }
        }

        // CPU: is it hot or held back?
        FormCard.FormHeader {
            maximumWidth: width - 1 // align with full-width cards
            title: i18nc("@title:group", "Processor")
        }
        FormCard.FormCard {
            maximumWidth: width - 1 // align with full-width cards
            FormCard.FormTextDelegate {
                text: Tune.system.cpuModel || i18nc("@label", "Processor")
                description: i18nc("cpu", "%1 cores and %2 threads · %3",
                                   Tune.system.cpuCores || 0, Tune.system.cpuThreads || 0, Tune.system.cpuTempText || "—")
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormTextDelegate {
                text: i18nc("@label", "Speed")
                description: i18nc("cpu clocks", "%1 MHz now, from %2 to %3 MHz · Turbo: %4\nPer core: %5",
                                   Tune.system.cpuCurMhz || 0,
                                   Tune.system.cpuMinMhz || 0,
                                   Tune.system.cpuMaxMhz || 0,
                                   Tune.system.cpuTurboEnabled ? i18nc("turbo", "on") : i18nc("turbo", "off"),
                                   Tune.system.cpuPerCoreMhzText || "—")
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormTextDelegate {
                text: i18nc("@label", "Power management")
                description: i18nc("gov", "Governor: %1 · Preference: %2 · Driver: %3 · Power: %4",
                                   Tune.system.cpuGovernor || "—",
                                   Tune.system.cpuEpp || "—",
                                   Tune.system.cpuDriver || "—",
                                   Tune.system.powerHeadline || "—")
            }
        }

        // All Temperature Sensors (uniform height cards)
        Kirigami.Heading { level: 3; text: i18nc("@title", "Temperature sensors") }
        GridLayout {
            Layout.fillWidth: true
            columns: page.width >= Kirigami.Units.gridUnit * 44 ? 3 : 2
            columnSpacing: Kirigami.Units.smallSpacing
            rowSpacing: Kirigami.Units.smallSpacing
            Repeater {
                model: Tune.sensors
                Kirigami.AbstractCard {
                    required property var modelData
                    Layout.preferredWidth: 1
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentItem: RowLayout {
                        QQC2.Label { Layout.fillWidth: true; text: modelData.label; font.pointSize: Kirigami.Theme.smallFont.pointSize; elide: Text.ElideRight }
                        QQC2.Label {
                            text: modelData.tempText
                            font.bold: true
                            color: modelData.tempC >= 80 ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                        }
                    }
                }
            }
        }

        // Physical Disks & Temperatures
        Kirigami.Heading { level: 3; text: i18nc("@title", "Drives") }
        Kirigami.Card {
            Layout.fillWidth: true
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 5.5; text: i18nc("@title:column", "Drive"); font.bold: true; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.72 }
                    QQC2.Label { Layout.fillWidth: true; text: i18nc("col", "Model"); font.bold: true; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.72 }
                    QQC2.Label { visible: page.width > Kirigami.Units.gridUnit * 46; Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: i18nc("@title:column", "Connection"); font.bold: true; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.72 }
                    QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 6.5; text: i18nc("@title:column", "Type"); font.bold: true; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.72 }
                    QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: i18nc("col", "Size"); font.bold: true; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.72; horizontalAlignment: Text.AlignRight }
                    QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 6; text: i18nc("@title:column", "Temperature"); font.bold: true; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.72; horizontalAlignment: Text.AlignRight }
                }
                Kirigami.Separator { Layout.fillWidth: true }
                Repeater {
                    model: Tune.physicalDisks
                    RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 5.5; text: modelData.name; font.bold: true }
                        QQC2.Label { Layout.fillWidth: true; text: modelData.model; elide: Text.ElideRight }
                        QQC2.Label { visible: page.width > Kirigami.Units.gridUnit * 46; Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: modelData.transport; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.76 }
                        QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 6.5; text: modelData.mediaType; font.pointSize: Kirigami.Theme.smallFont.pointSize }
                        QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: modelData.sizeText; horizontalAlignment: Text.AlignRight }
                        QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 6; text: modelData.tempText; font.bold: true; horizontalAlignment: Text.AlignRight }
                    }
                }
            }
        }

        // Battery wear (laptops)
        FormCard.FormHeader {
            visible: !!Tune.system.hasBattery
            maximumWidth: width - 1 // align with full-width cards
            title: i18nc("@title:group", "Battery")
        }
        FormCard.FormCard {
            visible: !!Tune.system.hasBattery
            maximumWidth: width - 1 // align with full-width cards
            FormCard.FormTextDelegate {
                text: i18nc("@label", "Health")
                description: i18nc("bat", "Holds %1% of the original charge (%2 of %3 Wh) · %4 charge cycles",
                                   Tune.system.batteryHealthPct ?? 100,
                                   Tune.system.batteryFullWh ?? "—",
                                   Tune.system.batteryDesignWh ?? "—",
                                   Tune.system.batteryCycles ?? 0)
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormTextDelegate {
                text: i18nc("@label", "Now")
                description: Tune.system.batteryCharging
                    ? i18nc("battery", "%1%, charging at %2 W", Tune.system.batteryCapacityPct ?? 0, Tune.system.batteryRateW)
                    : i18nc("battery level, state, power", "%1%, %2 · %3 W", Tune.system.batteryCapacityPct ?? 0, Tune.system.batteryStatus, Tune.system.batteryRateW)
            }
        }
    }
}
