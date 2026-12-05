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
    title: i18nc("@title", "Cleanup")

    readonly property var selectedIds: Tune.selectedIds
    readonly property var selectedTargets: ListTools.sorted(Tune.cleanTargets.filter(t => selectedIds.includes(t.id)), "bytes")

    readonly property var visibleTargets: ListTools.sorted(Tune.cleanTargets.filter(t =>
        inCategory(t, filter.category) && ListTools.matches(filter.query, [t.title, t.subtitle, t.paths.join(" ")])), filter.sortKey)
    readonly property var trashTargets: selectedTargets.filter(t => t.useTrash)
    readonly property var deleteTargets: selectedTargets.filter(t => !t.useTrash)
    readonly property int hiddenSelectedCount: ListTools.count(selectedTargets, t => !visibleTargets.some(v => v.id === t.id))

    property alias filterBar: filter

    function inCategory(target, category) {
        switch (category) {
        case "safe": return target.safety === 0;
        case "dev": return target.safety === 1;
        case "review": return target.safety === 2;
        case "selected": return selectedIds.includes(target.id);
        case "admin": return target.requiresRoot;
        case "junk": return target.category === "junk" || target.category === "leftover";
        }
        return true;
    }

    function categoryEntry(key, label) {
        return { key: key, label: label, count: ListTools.count(Tune.cleanTargets, t => inCategory(t, key)) };
    }

    actions: [
        Kirigami.Action {
            icon.name: "view-refresh"
            text: i18nc("@action:button", "Scan Again")
            enabled: !Tune.busy
            onTriggered: Tune.scanCleanTargets()
        },
        Kirigami.Action {
            icon.name: "edit-select-all"
            text: i18nc("@action:button", "Select")
            enabled: Tune.cleanTargets.length > 0
            Kirigami.Action {
                icon.name: "security-high"
                text: i18nc("@action:inmenu", "Only safe items")
                onTriggered: Tune.selectSafePreset()
            }
            Kirigami.Action {
                icon.name: "applications-development"
                text: i18nc("@action:inmenu", "Safe and development items")
                onTriggered: Tune.selectDevPreset()
            }
            Kirigami.Action {
                icon.name: "edit-select-all"
                text: i18nc("@action:inmenu", "Everything in the list below")
                onTriggered: Tune.setTargetsSelected(page.visibleTargets.map(t => t.id), true)
            }
            Kirigami.Action {
                icon.name: "edit-select-none"
                text: i18nc("@action:inmenu", "Nothing")
                onTriggered: Tune.clearSelection()
            }
        }
    ]

    // Always in sight, so the total is clear while scrolling the list.
    footer: QQC2.ToolBar {
        visible: Tune.cleanTargets.length > 0
        position: QQC2.ToolBar.Footer
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing
            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.smallSpacing
                spacing: 0
                QQC2.Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    font.bold: true
                    text: page.selectedTargets.length === 0
                        ? i18nc("@info", "Nothing selected")
                        : i18ncp("@info", "%1 item selected · %2", "%1 items selected · %2", page.selectedTargets.length, Tune.selectedCleanText)
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    visible: page.hiddenSelectedCount > 0
                    elide: Text.ElideRight
                    font: Kirigami.Theme.smallFont
                    color: Kirigami.Theme.neutralTextColor
                    text: i18ncp("@info", "%1 of them is hidden by the filter", "%1 of them are hidden by the filter", page.hiddenSelectedCount)
                }
            }
            QQC2.Button {
                icon.name: "system-run"
                text: i18nc("@action:button", "Simulate")
                QQC2.ToolTip.text: i18nc("@info:tooltip", "List what would be deleted or moved to the Trash, without changing anything and without asking for a password")
                QQC2.ToolTip.visible: hovered
                enabled: !Tune.busy && page.selectedTargets.length > 0
                onClicked: Tune.executeClean(false, true)
            }
            QQC2.Button {
                highlighted: true
                icon.name: "edit-clear-all"
                text: i18nc("@action:button", "Clean Selected…")
                enabled: !Tune.busy && page.selectedTargets.length > 0
                onClicked: confirmDialog.open()
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.mediumSpacing

        QQC2.Label {
            Layout.fillWidth: true
            visible: Tune.cleanTargets.length > 0
            wrapMode: Text.WordWrap
            opacity: 0.8
            text: i18nc("@info", "Choose what to clean. Logins, browser sessions, Git repositories and personal settings are never touched. Junk files and leftovers go to the Trash, so you can still restore them. Use Simulate to see the exact list first.")
        }

        FilterBar {
            id: filter
            visible: Tune.cleanTargets.length > 0
            placeholderText: i18nc("@info:placeholder", "Search by name or folder…")
            categories: [
                page.categoryEntry("all", i18nc("filter", "All")),
                page.categoryEntry("safe", i18nc("filter", "Safe")),
                page.categoryEntry("dev", i18nc("filter", "Development")),
                page.categoryEntry("review", i18nc("filter", "Review first")),
                page.categoryEntry("junk", i18nc("filter", "Junk and leftovers")),
                page.categoryEntry("admin", i18nc("filter", "Needs password")),
                page.categoryEntry("selected", i18nc("filter", "Selected"))
            ]
            sortOptions: [
                { key: "bytes", label: i18nc("sort", "Largest first") },
                { key: "title", label: i18nc("sort", "Name") }
            ]
            shown: page.visibleTargets.length
            total: Tune.cleanTargets.length
        }

        Repeater {
            model: page.visibleTargets
            Kirigami.AbstractCard {
                id: targetCard
                required property var modelData
                readonly property bool isSelected: page.selectedIds.includes(modelData.id)
                Layout.fillWidth: true
                showClickFeedback: true
                Accessible.name: modelData.title
                onClicked: Tune.setTargetSelected(modelData.id, !isSelected)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.mediumSpacing
                    QQC2.CheckBox {
                        checked: targetCard.isSelected
                        Accessible.name: targetCard.modelData.title
                        onToggled: {
                            Tune.setTargetSelected(targetCard.modelData.id, checked);
                            checked = Qt.binding(() => targetCard.isSelected);
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: targetCard.modelData.title
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: targetCard.modelData.subtitle
                            font: Kirigami.Theme.smallFont
                            opacity: 0.8
                            wrapMode: Text.WordWrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                        }
                        QQC2.ToolButton {
                            id: pathsToggle
                            visible: targetCard.modelData.paths.length > 0 && !targetCard.modelData.requiresRoot
                            checkable: true
                            flat: true
                            icon.name: checked ? "arrow-up" : "arrow-down"
                            text: i18ncp("@action:button", "Show %1 path", "Show %1 paths", targetCard.modelData.paths.length)
                            font: Kirigami.Theme.smallFont
                        }
                        Repeater {
                            model: pathsToggle.checked ? targetCard.modelData.paths.slice(0, 40) : []
                            QQC2.Label {
                                required property string modelData
                                Layout.fillWidth: true
                                text: modelData
                                textFormat: Text.PlainText
                                font.family: "monospace"
                                font.pointSize: Kirigami.Theme.smallFont.pointSize
                                opacity: 0.8
                                elide: Text.ElideMiddle
                            }
                        }
                        QQC2.Label {
                            visible: pathsToggle.checked && targetCard.modelData.paths.length > 40
                            text: i18ncp("@info", "…and %1 more", "…and %1 more", targetCard.modelData.paths.length - 40)
                            font: Kirigami.Theme.smallFont
                            opacity: 0.7
                        }
                    }
                    StatusBadge {
                        visible: !!targetCard.modelData.useTrash
                        text: i18nc("badge", "Goes to Trash")
                        tooltipText: i18nc("@info:tooltip", "Moved to the Trash instead of deleted, so it can be restored. The space is freed when the Trash is emptied.")
                    }
                    StatusBadge {
                        visible: targetCard.modelData.requiresRoot
                        text: i18nc("badge", "Needs password")
                    }
                    StatusBadge {
                        text: targetCard.modelData.safety === 0 ? i18nc("badge", "Safe")
                            : targetCard.modelData.safety === 1 ? i18nc("badge", "Development") : i18nc("badge", "Review first")
                        badgeColor: targetCard.modelData.safety === 0 ? Kirigami.Theme.positiveTextColor
                            : targetCard.modelData.safety === 1 ? Kirigami.Theme.textColor : Kirigami.Theme.neutralTextColor
                    }
                    QQC2.Label {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 5
                        horizontalAlignment: Text.AlignRight
                        text: targetCard.modelData.sizeText
                        font.bold: true
                    }
                }
            }
        }

        NoMatches { filter: filter }

        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.gridUnit * 4
            visible: Tune.cleanTargets.length === 0
            icon.name: Tune.busy ? "view-refresh" : "checkmark"
            text: Tune.busy ? i18nc("@info", "Looking for files to clean…") : i18nc("@info", "Nothing to clean right now")
        }
    }

    Kirigami.Dialog {
        id: confirmDialog
        title: i18nc("@title:window", "Clean the selected items?")
        preferredWidth: Kirigami.Units.gridUnit * 30
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                icon.name: "system-run"
                text: i18nc("@action:button", "Simulate First")
                onTriggered: {
                    confirmDialog.close();
                    Tune.executeClean(false, true);
                }
            },
            Kirigami.Action {
                icon.name: "edit-clear-all"
                text: i18nc("@action:button", "Clean %1", Tune.selectedCleanText)
                onTriggered: {
                    confirmDialog.close();
                    Tune.executeClean(snapSwitch.visible && snapSwitch.checked);
                }
            }
        ]
        ColumnLayout {
            spacing: Kirigami.Units.mediumSpacing
            QQC2.Label {
                Layout.fillWidth: true
                visible: page.trashTargets.length > 0
                wrapMode: Text.WordWrap
                font.bold: true
                text: i18nc("@info", "Moved to the Trash (can be restored):")
            }
            Repeater {
                model: page.trashTargets
                RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        source: "user-trash"
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                    QQC2.Label { Layout.fillWidth: true; text: modelData.title; elide: Text.ElideRight }
                    QQC2.Label { text: modelData.sizeText; opacity: 0.8 }
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                visible: page.deleteTargets.length > 0
                wrapMode: Text.WordWrap
                font.bold: true
                text: i18nc("@info", "Deleted permanently (they don't go to the Trash):")
            }
            Repeater {
                model: page.deleteTargets
                RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        source: modelData.safety === 2 ? "dialog-warning" : "checkmark"
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                    QQC2.Label { Layout.fillWidth: true; text: modelData.title; elide: Text.ElideRight }
                    QQC2.Label { text: modelData.sizeText; opacity: 0.8 }
                }
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: page.deleteTargets.some(t => t.safety === 2)
                type: Kirigami.MessageType.Warning
                text: i18nc("@info", "The items with a warning may be hard to get back. Make sure you don't need them.")
            }
            QQC2.Label {
                Layout.fillWidth: true
                visible: Tune.selectedRequiresRoot
                wrapMode: Text.WordWrap
                opacity: 0.8
                text: i18nc("@info", "Your password will be requested next.")
            }
            QQC2.CheckBox {
                id: snapSwitch
                visible: !!Tune.system.snapperPresent && Tune.selectedRequiresRoot
                checked: true
                text: i18nc("@option:check", "Create a system snapshot first (recommended)")
            }
        }
    }
}
