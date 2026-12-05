// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import app.ktune.backend
import "components"
import "components/ListTools.js" as ListTools

Kirigami.ScrollablePage {
    id: page
    title: i18nc("@title", "Startup")

    readonly property var visibleItems: ListTools.sorted(Tune.startupItems.filter(it =>
        inCategory(it, filter.category) && inState(it, stateFilter) && ListTools.matches(filter.query, [it.name, it.description, it.filePath])), filter.sortKey)
    property string stateFilter: "any" // "any", "enabled", "disabled", "running"

    property alias filterBar: filter

    function inCategory(item, category) {
        return category === "all" || item.sourceKind === category;
    }

    function inState(item, state) {
        switch (state) {
        case "enabled": return item.enabled;
        case "disabled": return !item.enabled;
        case "running": return item.active;
        }
        return true;
    }

    function categoryEntry(key, label) {
        return { key: key, label: label, count: ListTools.count(Tune.startupItems, it => inCategory(it, key) && inState(it, stateFilter)) };
    }

    actions: [
        Kirigami.Action {
            icon.name: "view-refresh"
            text: i18nc("@action:button", "Refresh")
            enabled: !Tune.busy
            onTriggered: Tune.refreshStartup()
        }
    ]

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.mediumSpacing

        // What slows the boot down
        Kirigami.Card {
            Layout.fillWidth: true
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading {
                        level: 3
                        Layout.fillWidth: true
                        text: (Tune.system.bootTotalSecs ?? 0) > 0
                            ? i18nc("@title", "The last boot took %1", Tune.system.bootTotalText)
                            : i18nc("@title", "Boot time")
                    }
                }
                QQC2.Label {
                    visible: Tune.bootBlame.length === 0
                    opacity: 0.74
                    text: i18nc("boot", "The system did not report how long the boot took.")
                }
                QQC2.Label {
                    visible: Tune.bootBlame.length > 0
                    text: i18nc("boot", "What took the longest:")
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    opacity: 0.74
                }
                Repeater {
                    model: Tune.bootBlame
                    RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.mediumSpacing
                        QQC2.Label {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 16
                            text: modelData.unit
                            elide: Text.ElideMiddle
                        }
                        ThinBar {
                            Layout.fillWidth: true
                            barHeight: 6
                            ratio: modelData.durationMs / Math.max(1, Tune.bootBlame[0].durationMs)
                            barColor: modelData.durationMs > 2500 ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.highlightColor
                        }
                        QQC2.Label {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 5
                            horizontalAlignment: Text.AlignRight
                            text: modelData.durationText
                            font.bold: true
                            color: modelData.durationMs > 2500 ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.textColor
                        }
                    }
                }
                Kirigami.Separator { Layout.fillWidth: true }
                RowLayout {
                    Layout.fillWidth: true
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        QQC2.Label { text: i18nc("@option:check", "Don't wait for the network during boot"); font.bold: true }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: i18nc("@info", "Waiting can add several seconds to the boot. The Wi-Fi still connects normally.")
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            opacity: 0.74
                            wrapMode: Text.WordWrap
                        }
                    }
                    QQC2.Switch {
                        id: waitOnlineSwitch
                        checked: !Tune.system.waitOnlineEnabled
                        enabled: !Tune.busy
                        onToggled: {
                            const skip = checked;
                            waitOnlineSwitch.checked = Qt.binding(() => !Tune.system.waitOnlineEnabled);
                            startupAdminDlg.actionTitle = skip ? i18nc("@title:window", "Don't wait for the network?") : i18nc("@title:window", "Wait for the network at boot?");
                            startupAdminDlg.whyText = skip ? i18nc("why", "The computer will finish starting without waiting for the Wi-Fi to connect.")
                                                           : i18nc("why", "The computer will wait for the network before it finishes starting.");
                            startupAdminDlg.riskText = i18nc("risk", "Network folders mounted at boot may not be ready. You can undo this in Diagnostics → History and automation.");
                            startupAdminDlg.commandText = skip ? "systemctl disable NetworkManager-wait-online.service" : "systemctl enable NetworkManager-wait-online.service";
                            startupAdminDlg.requiresSudo = true;
                            startupAdminDlg.onConfirmCallback = () => Tune.setWaitOnlineEnabled(!skip);
                            startupAdminDlg.open();
                        }
                    }
                }
            }
        }

        Kirigami.Heading { level: 3; text: i18nc("@title", "Apps and services that start automatically") }

        FilterBar {
            id: filter
            visible: Tune.startupItems.length > 0
            placeholderText: i18nc("@info:placeholder", "Search by name, description or file…")
            categories: [
                page.categoryEntry("all", i18nc("filter", "All")),
                page.categoryEntry("autostart", i18nc("filter", "Login apps")),
                page.categoryEntry("system-unit", i18nc("filter", "System services")),
                page.categoryEntry("user-unit", i18nc("filter", "User services"))
            ]
            sortOptions: [
                { key: "memoryBytes", label: i18nc("sort", "Most memory") },
                { key: "bootImpactMs", label: i18nc("sort", "Slowest at boot") },
                { key: "name", label: i18nc("sort", "Name") }
            ]
            shown: page.visibleItems.length
            total: Tune.startupItems.length
            extraActive: page.stateFilter !== "any"
            onResetRequested: page.stateFilter = "any"
            extraControls: QQC2.ComboBox {
                readonly property var keys: ["any", "enabled", "disabled", "running"]
                model: [i18nc("state filter", "Any state"), i18nc("state filter", "Turned on"), i18nc("state filter", "Turned off"), i18nc("state filter", "Running now")]
                Accessible.name: i18nc("@label:listbox", "State")
                currentIndex: keys.indexOf(page.stateFilter)
                onActivated: index => page.stateFilter = keys[index]
            }
        }

        Repeater {
            model: page.visibleItems
            Kirigami.AbstractCard {
                id: itemCard
                required property var modelData
                Layout.fillWidth: true
                contentItem: RowLayout {
                    spacing: Kirigami.Units.mediumSpacing
                    Kirigami.Icon {
                        source: itemCard.modelData.iconName || "system-run"
                        fallback: "system-run"
                        opacity: itemCard.modelData.enabled ? 1 : 0.5
                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        QQC2.Label { text: itemCard.modelData.name; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
                        QQC2.Label {
                            readonly property string fileName: itemCard.modelData.filePath.split("/").pop()
                            Layout.fillWidth: true
                            text: itemCard.modelData.description ? i18nc("description · file name", "%1 · %2", itemCard.modelData.description, fileName) : fileName
                            font: Kirigami.Theme.smallFont
                            opacity: 0.8
                            wrapMode: Text.WordWrap
                        }
                    }
                    StatusBadge {
                        visible: itemCard.modelData.bootImpactText !== ""
                        text: i18nc("badge, time added to the boot", "%1 at boot", itemCard.modelData.bootImpactText)
                        badgeColor: itemCard.modelData.bootImpactMs > 2000 ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.textColor
                    }
                    StatusBadge {
                        visible: itemCard.modelData.active
                        text: itemCard.modelData.memoryText ? i18nc("badge, with memory in use", "Running · %1", itemCard.modelData.memoryText) : i18nc("badge", "Running")
                        badgeColor: Kirigami.Theme.positiveTextColor
                    }
                    QQC2.Switch {
                        id: unitSwitch
                        checked: itemCard.modelData.enabled
                        enabled: !Tune.busy
                        Accessible.name: itemCard.modelData.name
                        QQC2.ToolTip.text: itemCard.modelData.sourceKind === "autostart"
                            ? i18nc("@info:tooltip", "Start this app when you log in")
                            : i18nc("@info:tooltip", "Start this service now and at every boot")
                        QQC2.ToolTip.visible: hovered
                        onToggled: {
                            const item = itemCard.modelData;
                            const turnOn = checked;
                            unitSwitch.checked = Qt.binding(() => itemCard.modelData.enabled);
                            if (!item.requiresRoot) {
                                Tune.setStartupEnabled(item.id, item.sourceKind, item.filePath, turnOn, true);
                                return;
                            }
                            startupAdminDlg.actionTitle = turnOn
                                ? i18nc("@title:window", "Turn on %1?", item.name)
                                : i18nc("@title:window", "Turn off %1?", item.name);
                            startupAdminDlg.whyText = item.description;
                            startupAdminDlg.riskText = item.essentialWarning && !turnOn
                                ? i18nc("risk", "Your bank's website may stop working in the browser. You can undo this in Diagnostics → History and automation.")
                                : i18nc("risk", "This takes effect now and at every boot. You can undo it in Diagnostics → History and automation.");
                            startupAdminDlg.commandText = "systemctl " + (turnOn ? "enable --now " : "disable --now ") + item.filePath;
                            startupAdminDlg.requiresSudo = true;
                            startupAdminDlg.onConfirmCallback = () => Tune.setStartupEnabled(item.id, item.sourceKind, item.filePath, turnOn, true);
                            startupAdminDlg.open();
                        }
                    }
                }
            }
        }

        NoMatches { filter: filter }

        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            visible: Tune.startupItems.length === 0
            icon.name: Tune.busy ? "view-refresh" : "system-run-symbolic"
            text: Tune.busy ? i18nc("@info", "Loading…") : i18nc("@info", "Nothing starts automatically")
        }
    }

    AdminConfirmDialog {
        id: startupAdminDlg
    }
}
