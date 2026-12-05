// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Window
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import app.ktune.backend
import "components"
import "components/ListTools.js" as ListTools

Kirigami.ScrollablePage {
    id: page
    title: i18nc("@title", "Processes")

    readonly property var visibleProcesses: ListTools.sorted(Tune.processes.filter(p =>
        inCategory(p, filter.category) && ListTools.matches(filter.query, [p.name, p.commandLine, p.pid])), filter.sortKey)

    property alias filterBar: filter

    // The list refreshes by itself while it is on screen. It holds still while
    // the pointer is over it (so a row does not move away from the click), while
    // a dialog is open, when paused and when the window is minimized.
    property bool paused: false
    // CPU is a share of the whole processor: one busy core is 100 / cores.
    readonly property real oneCorePercent: 100 / Math.max(1, Tune.processTotals.cpuCount ?? 1)
    readonly property bool windowShown: {
        const w = page.Window.window;
        return w ? w.visible && w.visibility !== Window.Minimized : true;
    }
    readonly property bool holdingStill: listHover.hovered || endDialog.visible
    readonly property bool liveWanted: page.visible && page.windowShown && !page.paused && !page.holdingStill

    Binding {
        target: Tune
        property: "liveProcesses"
        value: page.liveWanted
    }

    readonly property var intervals: [
        { ms: 1000, label: i18nc("refresh interval", "Every second") },
        { ms: 2000, label: i18nc("refresh interval", "Every 2 seconds") },
        { ms: 5000, label: i18nc("refresh interval", "Every 5 seconds") }
    ]

    function inCategory(process, category) {
        switch (category) {
        case "closable": return !process.isProtected;
        case "protected": return process.isProtected;
        case "busy": return process.cpuPercent >= page.oneCorePercent / 4;
        }
        return true;
    }

    function categoryEntry(key, label) {
        return { key: key, label: label, count: ListTools.count(Tune.processes, p => inCategory(p, key)) };
    }

    actions: [
        Kirigami.Action {
            icon.name: page.paused ? "media-playback-start" : "media-playback-pause"
            text: page.paused ? i18nc("@action:button", "Resume") : i18nc("@action:button", "Pause")
            tooltip: page.paused ? i18nc("@info:tooltip", "Update the list by itself again")
                                 : i18nc("@info:tooltip", "Stop updating the list, to look at it calmly")
            onTriggered: page.paused = !page.paused
        },
        Kirigami.Action {
            icon.name: "chronometer"
            text: page.intervals.find(i => i.ms === Tune.liveIntervalMs)?.label ?? i18nc("@action:button", "Update interval")
            tooltip: i18nc("@info:tooltip", "How often the list is updated")
            Kirigami.Action {
                text: page.intervals[0].label
                checkable: true
                checked: Tune.liveIntervalMs === page.intervals[0].ms
                onTriggered: Tune.liveIntervalMs = page.intervals[0].ms
            }
            Kirigami.Action {
                text: page.intervals[1].label
                checkable: true
                checked: Tune.liveIntervalMs === page.intervals[1].ms
                onTriggered: Tune.liveIntervalMs = page.intervals[1].ms
            }
            Kirigami.Action {
                text: page.intervals[2].label
                checkable: true
                checked: Tune.liveIntervalMs === page.intervals[2].ms
                onTriggered: Tune.liveIntervalMs = page.intervals[2].ms
            }
        }
    ]

    component HeaderLabel: QQC2.Label {
        font.bold: true
        font.pointSize: Kirigami.Theme.smallFont.pointSize
        opacity: 0.8
        elide: Text.ElideRight
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.mediumSpacing

        // Whole machine, measured between two updates
        RowLayout {
            Layout.fillWidth: true
            visible: Tune.processes.length > 0
            spacing: Kirigami.Units.largeSpacing

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                QQC2.Label {
                    text: i18nc("@label live total", "Processor: %1", Tune.processTotals.cpuText ?? "—")
                    font.bold: true
                }
                ThinBar { Layout.fillWidth: true; ratio: (Tune.processTotals.cpuPercent ?? 0) / 100 }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                QQC2.Label {
                    text: i18nc("@label live total", "Memory: %1", Tune.processTotals.memText ?? "—")
                    font.bold: true
                }
                ThinBar { Layout.fillWidth: true; ratio: (Tune.processTotals.memPercent ?? 0) / 100 }
            }
            ColumnLayout {
                spacing: 2
                QQC2.Label {
                    text: i18ncp("@label live total", "%1 process", "%1 processes", Tune.processTotals.processCount ?? Tune.processes.length)
                    font.bold: true
                }
                RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Rectangle {
                        implicitWidth: Kirigami.Units.smallSpacing * 2
                        implicitHeight: implicitWidth
                        radius: width / 2
                        color: Tune.liveProcesses ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.disabledTextColor
                    }
                    QQC2.Label {
                        font: Kirigami.Theme.smallFont
                        opacity: 0.8
                        text: Tune.liveProcesses ? i18nc("@info live status", "Live")
                            : page.paused ? i18nc("@info live status", "Paused")
                            : page.holdingStill ? i18nc("@info live status", "Holding still while you look")
                            : i18nc("@info live status", "Not updating")
                    }
                }
            }
        }

        FilterBar {
            id: filter
            visible: Tune.processes.length > 0
            placeholderText: i18nc("@info:placeholder", "Search by name, command or PID…")
            categories: [
                page.categoryEntry("all", i18nc("filter", "All")),
                page.categoryEntry("busy", i18nc("filter", "Using the CPU")),
                page.categoryEntry("closable", i18nc("filter", "Can be ended")),
                page.categoryEntry("protected", i18nc("filter", "Protected"))
            ]
            sortOptions: [
                { key: "rssBytes", label: i18nc("sort", "Most memory") },
                { key: "cpuPercent", label: i18nc("sort", "Most CPU") },
                { key: "ioRateBytes", label: i18nc("sort", "Most disk use now") },
                { key: "ioBytes", label: i18nc("sort", "Most disk use in total") },
                { key: "name", label: i18nc("sort", "Name") }
            ]
            shown: page.visibleProcesses.length
            total: Tune.processes.length
        }

        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.gridUnit * 4
            visible: Tune.processes.length === 0
            icon.name: "view-process-all"
            text: page.paused ? i18nc("@info", "The list is paused. Click Resume to see the processes.") : i18nc("@info", "Listing processes…")
        }

        Kirigami.AbstractCard {
            visible: page.visibleProcesses.length > 0
            Layout.fillWidth: true
            HoverHandler { id: listHover }
            contentItem: ColumnLayout {
                spacing: 2

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    HeaderLabel { Layout.fillWidth: true; text: i18nc("@title:column", "Process") }
                    HeaderLabel { Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: i18nc("@title:column", "Memory"); horizontalAlignment: Text.AlignRight }
                    HeaderLabel {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 4
                        text: i18nc("@title:column", "CPU")
                        horizontalAlignment: Text.AlignRight
                        QQC2.ToolTip.visible: cpuHeaderHover.hovered
                        QQC2.ToolTip.text: i18ncp("@info:tooltip", "Share of the whole processor (%1 core), measured since the last update.",
                                                  "Share of the whole processor (%1 cores), measured since the last update.", Tune.processTotals.cpuCount ?? 1)
                        HoverHandler { id: cpuHeaderHover }
                    }
                    HeaderLabel { Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: i18nc("@title:column disk read and write per second", "Disk/s"); horizontalAlignment: Text.AlignRight }
                    Item { Layout.preferredWidth: Kirigami.Units.gridUnit * 7 }
                }

                Repeater {
                    model: page.visibleProcesses.slice(0, more.limit)
                    ColumnLayout {
                        id: processRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 2
                        Kirigami.Separator { Layout.fillWidth: true; opacity: 0.5 }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                QQC2.Label { Layout.fillWidth: true; text: processRow.modelData.name; font.bold: true; elide: Text.ElideRight }
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: i18nc("process id · command line", "PID %1 · %2", String(processRow.modelData.pid), processRow.modelData.commandLine)
                                    textFormat: Text.PlainText
                                    font: Kirigami.Theme.smallFont
                                    opacity: 0.8
                                    elide: Text.ElideMiddle
                                }
                            }
                            QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: processRow.modelData.rssText; horizontalAlignment: Text.AlignRight }
                            QQC2.Label {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 4
                                text: processRow.modelData.cpuText
                                horizontalAlignment: Text.AlignRight
                                color: processRow.modelData.cpuPercent >= page.oneCorePercent * 0.9 ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                            }
                            QQC2.Label {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 5
                                text: processRow.modelData.ioRateText ?? processRow.modelData.ioText
                                horizontalAlignment: Text.AlignRight
                                QQC2.ToolTip.visible: ioHover.hovered
                                QQC2.ToolTip.text: i18nc("@info:tooltip", "Read and written since it started: %1", processRow.modelData.ioText)
                                HoverHandler { id: ioHover }
                            }
                            Item {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 7
                                Layout.preferredHeight: endButton.implicitHeight
                                QQC2.ToolButton {
                                    id: endButton
                                    anchors.right: parent.right
                                    visible: !processRow.modelData.isProtected
                                    enabled: !Tune.busy
                                    icon.name: "process-stop"
                                    text: i18nc("@action:button", "End…")
                                    onClicked: {
                                        endDialog.pid = processRow.modelData.pid;
                                        endDialog.processName = processRow.modelData.name;
                                        endDialog.open();
                                    }
                                }
                                StatusBadge {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: processRow.modelData.isProtected
                                    text: i18nc("badge", "Protected")
                                    tooltipText: i18nc("@info:tooltip", "The desktop needs this process, so it cannot be ended here.")
                                }
                            }
                        }
                    }
                }
            }
        }

        ShowMoreButton {
            id: more
            step: 25
            total: page.visibleProcesses.length
        }

        NoMatches { filter: filter }
    }

    Kirigami.PromptDialog {
        id: endDialog
        property int pid: -1
        property string processName: ""

        title: i18nc("@title:window", "End %1?", processName)
        subtitle: i18nc("@info", "Anything not saved in this program may be lost. If the process belongs to the system, your password will be requested.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                icon.name: "process-stop"
                text: i18nc("@action:button", "End Process")
                onTriggered: {
                    endDialog.close();
                    Tune.terminateProcess(endDialog.pid, false);
                }
            }
        ]
    }
}
