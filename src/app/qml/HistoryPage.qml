// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import app.ktune.backend
import "components"
import "components/ListTools.js" as ListTools

// What KTune changed (and how to undo it), snapshots and automatic cleanup.
Kirigami.ScrollablePage {
    id: page
    title: i18nc("@title", "History and automation")

    property bool autoEnabled: !!Tune.autopilotConfig.enabled
    property int warnPct: Tune.autopilotConfig.diskWarnPercent ?? 80
    property bool cThumbs: Tune.autopilotConfig.cleanThumbnails ?? true
    property bool cBrowser: Tune.autopilotConfig.cleanBrowserCache ?? true
    property bool cPlasma: Tune.autopilotConfig.cleanPlasmaCache ?? true
    property bool cTrash: Tune.autopilotConfig.cleanTrash ?? false

    Connections {
        target: Tune
        function onAutopilotChanged() {
            autoEnabled = !!Tune.autopilotConfig.enabled;
            warnPct = Tune.autopilotConfig.diskWarnPercent ?? 80;
            cThumbs = Tune.autopilotConfig.cleanThumbnails ?? true;
            cBrowser = Tune.autopilotConfig.cleanBrowserCache ?? true;
            cPlasma = Tune.autopilotConfig.cleanPlasmaCache ?? true;
            cTrash = Tune.autopilotConfig.cleanTrash ?? false;
        }
    }

    readonly property var visibleChanges: Tune.osHistory.filter(c =>
        inCategory(c, changeFilter.category) && ListTools.matches(changeFilter.query, [c.title, c.summary, c.timestampText]))
    readonly property var visibleActivity: Tune.actionHistory.filter(a =>
        (activityFilter.category === "all" || a.isCleanup === (activityFilter.category === "cleanups"))
        && ListTools.matches(activityFilter.query, [a.action, a.details, a.timestamp]))

    property alias filterBar: changeFilter

    function inCategory(change, category) {
        return category === "all" || change.reverted === (category === "reverted");
    }

    function applyConfig() {
        Tune.updateAutopilot(autoEnabled, warnPct, cThumbs, cBrowser, cPlasma, cTrash);
    }

    function askAdminConfirm(title, why, risk, cmd, needsSudo, cb) {
        adminConfirmDlg.actionTitle = title;
        adminConfirmDlg.whyText = why;
        adminConfirmDlg.riskText = risk;
        adminConfirmDlg.commandText = cmd;
        adminConfirmDlg.requiresSudo = needsSudo;
        adminConfirmDlg.onConfirmCallback = cb;
        adminConfirmDlg.open();
    }

    actions: [
        Kirigami.Action {
            visible: !!Tune.system.snapperPresent
            icon.name: "document-save"
            text: i18nc("@action:button", "Create Snapshot")
            enabled: !Tune.busy
            onTriggered: Tune.createSafetySnapshot("KTune: manual snapshot")
        },
        Kirigami.Action {
            icon.name: "media-playback-start"
            text: i18nc("@action:button", "Run Cleanup Now")
            enabled: !Tune.busy
            onTriggered: Tune.runAutopilotNow()
        }
    ]

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing

        // Every system change KTune made, each one reversible
        Kirigami.Card {
            Layout.fillWidth: true
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading {
                        level: 3
                        text: i18nc("@title", "Changes made by KTune")
                        Layout.fillWidth: true
                    }
                    QQC2.Button {
                        visible: Tune.osActiveChangeCount > 0
                        icon.name: "edit-undo"
                        text: i18nc("@action:button", "Undo All…")
                        enabled: !Tune.busy
                        onClicked: page.askAdminConfirm(
                            i18nc("@title:window", "Undo all changes?"),
                            i18nc("why", "Every setting, file and service goes back to how it was before KTune changed it."),
                            i18nc("risk", "Some services restart, and your password may be requested more than once."),
                            "",
                            false,
                            () => Tune.revertAllOsChanges()
                        )
                    }
                }
                QQC2.Label {
                    visible: (Tune.system.snapperCount ?? 0) > 0
                    Layout.fillWidth: true
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    opacity: 0.74
                    text: i18ncp("@info", "For bigger problems, there is also %1 Snapper snapshot of the whole system.", "For bigger problems, there are also %1 Snapper snapshots of the whole system.", Tune.system.snapperCount ?? 0)
                    wrapMode: Text.WordWrap
                }
                QQC2.Label {
                    visible: Tune.osHistory.length === 0
                    color: Kirigami.Theme.textColor
                    opacity: 0.74
                    wrapMode: Text.WordWrap
                    text: i18nc("history", "No changes so far. Everything KTune changes in the system appears here, so you can undo it.")
                }
                FilterBar {
                    id: changeFilter
                    visible: Tune.osHistory.length > 0
                    placeholderText: i18nc("@info:placeholder", "Search changes…")
                    categories: [
                        { key: "all", label: i18nc("filter, changes or activities", "All"), count: Tune.osHistory.length },
                        { key: "active", label: i18nc("filter", "Active"), count: Tune.osActiveChangeCount },
                        { key: "reverted", label: i18nc("filter", "Undone"), count: Tune.osHistory.length - Tune.osActiveChangeCount }
                    ]
                    shown: page.visibleChanges.length
                    total: Tune.osHistory.length
                }
                Repeater {
                    model: page.visibleChanges.slice(0, moreChanges.limit)
                    ColumnLayout {
                        id: changeRow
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
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: changeRow.modelData.title
                                    font.bold: true
                                    opacity: changeRow.modelData.reverted ? 0.7 : 1
                                    elide: Text.ElideRight
                                }
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    font: Kirigami.Theme.smallFont
                                    opacity: 0.8
                                    wrapMode: Text.WordWrap
                                    text: i18nc("date · details", "%1 · %2", changeRow.modelData.timestampText || "", changeRow.modelData.summary || "")
                                }
                            }
                            StatusBadge {
                                visible: changeRow.modelData.reverted
                                text: i18nc("badge", "Undone")
                            }
                            QQC2.Button {
                                visible: !changeRow.modelData.reverted
                                icon.name: "edit-undo"
                                text: i18nc("@action:button", "Undo…")
                                enabled: !Tune.busy
                                onClicked: {
                                    const id = changeRow.modelData.id;
                                    page.askAdminConfirm(
                                        i18nc("@title:window", "Undo this change?"),
                                        changeRow.modelData.title + "\n" + (changeRow.modelData.summary || ""),
                                        i18nc("risk", "The previous setting is restored. Your password may be requested."),
                                        "",
                                        false,
                                        () => Tune.revertOsChange(id));
                                }
                            }
                        }
                    }
                }
                ShowMoreButton {
                    id: moreChanges
                    step: 8
                    total: page.visibleChanges.length
                }
                NoMatches { filter: changeFilter }
            }
        }

        FormCard.FormHeader {
            maximumWidth: width - 1 // align with full-width cards
            title: i18nc("@title:group", "Automatic weekly cleanup")
        }
        FormCard.FormCard {
            maximumWidth: width - 1 // align with full-width cards
            FormCard.FormSwitchDelegate {
                text: i18nc("@option:check", "Clean every Sunday at 10:00")
                description: i18nc("@info", "Runs in the background, without a password, and shows a notification with the result.")
                checked: page.autoEnabled
                onToggled: {
                    page.autoEnabled = checked;
                    page.applyConfig();
                }
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSpinBoxDelegate {
                label: i18nc("@label", "Warn when the disk is this full (%)")
                from: 60
                to: 95
                stepSize: 5
                value: page.warnPct
                onValueChanged: {
                    if (value !== page.warnPct) {
                        page.warnPct = value;
                        page.applyConfig();
                    }
                }
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormCheckDelegate {
                text: i18nc("@option:check", "Image and video thumbnails")
                checked: page.cThumbs
                onToggled: { page.cThumbs = checked; page.applyConfig(); }
            }
            FormCard.FormCheckDelegate {
                text: i18nc("@option:check", "Browser cache (logins and tabs are kept)")
                checked: page.cBrowser
                onToggled: { page.cBrowser = checked; page.applyConfig(); }
            }
            FormCard.FormCheckDelegate {
                text: i18nc("@option:check", "Plasma and graphics cache")
                checked: page.cPlasma
                onToggled: { page.cPlasma = checked; page.applyConfig(); }
            }
            FormCard.FormCheckDelegate {
                text: i18nc("@option:check", "Empty the Trash (its files are deleted permanently)")
                checked: page.cTrash
                onToggled: { page.cTrash = checked; page.applyConfig(); }
            }
        }

        Kirigami.Card {
            Layout.fillWidth: true
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Heading { level: 3; text: i18nc("@title", "Recent activity") }
                QQC2.Label {
                    visible: Tune.actionHistory.length === 0
                    opacity: 0.8
                    text: i18nc("@info", "Cleanups and applied profiles will appear here.")
                }
                FilterBar {
                    id: activityFilter
                    visible: Tune.actionHistory.length > 0
                    primary: false
                    placeholderText: i18nc("@info:placeholder", "Search activity…")
                    categories: [
                        { key: "all", label: i18nc("filter, changes or activities", "All"), count: Tune.actionHistory.length },
                        { key: "cleanups", label: i18nc("filter", "Cleanups"), count: ListTools.count(Tune.actionHistory, a => a.isCleanup) },
                        { key: "profiles", label: i18nc("filter", "Profiles"), count: ListTools.count(Tune.actionHistory, a => !a.isCleanup) }
                    ]
                    shown: page.visibleActivity.length
                    total: Tune.actionHistory.length
                }
                Repeater {
                    model: page.visibleActivity.slice(0, moreActivity.limit)
                    ColumnLayout {
                        id: activityRow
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
                                QQC2.Label { Layout.fillWidth: true; text: activityRow.modelData.action; font.bold: true; elide: Text.ElideRight }
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: i18nc("date · details", "%1 · %2", activityRow.modelData.timestamp, activityRow.modelData.details)
                                    font: Kirigami.Theme.smallFont
                                    opacity: 0.8
                                    wrapMode: Text.WordWrap
                                }
                            }
                            QQC2.Label {
                                visible: activityRow.modelData.freedBytes > 0
                                text: activityRow.modelData.freedText
                                font.bold: true
                                color: Kirigami.Theme.positiveTextColor
                            }
                        }
                    }
                }
                ShowMoreButton {
                    id: moreActivity
                    step: 8
                    total: page.visibleActivity.length
                }
                NoMatches { filter: activityFilter }
            }
        }
    }

    AdminConfirmDialog {
        id: adminConfirmDlg
    }
}
