// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import app.ktune.backend
import "components"

// Every performance setting lives here, once. All system changes are
// recorded in Diagnostics → History & Automation and can be reverted.
Kirigami.ScrollablePage {
    id: page
    title: i18nc("@title", "Performance Tuning")

    property string previewId: ""
    property string previewName: ""
    property string previewTradeoff: ""
    property string previewCmd: ""

    function askAdminConfirm(title, why, risk, cmd, needsSudo, cb) {
        adminConfirmDlg.actionTitle = title;
        adminConfirmDlg.whyText = why;
        adminConfirmDlg.riskText = risk;
        adminConfirmDlg.commandText = cmd;
        adminConfirmDlg.requiresSudo = needsSudo;
        adminConfirmDlg.onConfirmCallback = cb;
        adminConfirmDlg.open();
    }

    function modeLabel(mode) {
        switch (mode) {
        case "gaming": return i18nc("scx mode", "Gaming");
        case "lowlatency": return i18nc("scx mode", "Low latency");
        case "powersave": return i18nc("scx mode", "Power save");
        }
        return i18nc("scx mode", "Automatic");
    }

    function currentSchedulerIndex() {
        const cur = (Tune.system.scxScheduler ?? "").toLowerCase();
        const i = scxSchedCombo.keys.indexOf(cur);
        return cur && i >= 0 ? i : 0;
    }

    function askSwitchScheduler(sched, mode) {
        page.askAdminConfirm(
            i18nc("@title:window", "Change the CPU scheduler?"),
            sched === "none" ? i18nc("why", "Goes back to the kernel default.") : i18nc("why", "Changes to %1, in %2 mode.", "scx_" + sched, modeLabel(mode)),
            i18nc("risk", "It affects the speed and power use of the whole system. You can undo this in Diagnostics → History and automation."),
            sched === "none" ? "scxctl stop" : ("scxctl switch -s " + sched + " -m " + mode),
            true,
            () => Tune.switchScxScheduler(sched, mode));
    }

    function askSwappiness(value) {
        page.askAdminConfirm(
            i18nc("@title:window", "Set swappiness to %1?", value),
            value >= 150 ? i18nc("why", "Compresses idle memory earlier, leaving more room for the programs in use.")
                         : i18nc("why", "Sets how early the system moves idle memory to the swap."),
            i18nc("risk", "High values only help with zram. You can undo this in Diagnostics → History and automation."),
            "sysctl -w vm.swappiness=" + value + " (/etc/sysctl.d/99-ktune-swappiness.conf)",
            true,
            () => Tune.setSwappiness(value));
    }

    actions: [
        Kirigami.Action {
            icon.name: "view-refresh"
            text: i18nc("@action:button", "Refresh")
            enabled: !Tune.busy
            onTriggered: Tune.refreshSystemOnly()
        }
    ]

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: !!Tune.boostRollback.active
            type: Kirigami.MessageType.Information
            showCloseButton: false
            text: i18nc("boost", "Profile \"%1\" active since %2. Your previous settings are saved.",
                        Tune.boostRollback.activeProfileName || "",
                        Tune.boostRollback.appliedAtText || "")
            actions: [
                Kirigami.Action {
                    icon.name: "edit-undo"
                    text: i18nc("@action:button", "Restore Previous Settings")
                    enabled: !Tune.busy
                    onTriggered: Tune.rollbackBoost()
                }
            ]
        }

        // One-click profiles
        Kirigami.Heading { level: 3; text: i18nc("@title", "Profiles") }
        GridLayout {
            Layout.fillWidth: true
            columns: page.width >= Kirigami.Units.gridUnit * 48 ? 2 : 1
            columnSpacing: Kirigami.Units.mediumSpacing
            rowSpacing: Kirigami.Units.mediumSpacing

            Repeater {
                model: Tune.boostProfiles
                Kirigami.AbstractCard {
                    required property var modelData
                    readonly property bool isCurrent: !!Tune.boostRollback.active && Tune.boostRollback.activeProfileId === modelData.id
                    Layout.preferredWidth: 1
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentItem: ColumnLayout {
                        spacing: Kirigami.Units.smallSpacing
                        RowLayout {
                            Layout.fillWidth: true
                            Kirigami.Heading { level: 4; text: modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                            StatusBadge {
                                visible: isCurrent
                                text: i18nc("boost", "Active")
                                badgeColor: Kirigami.Theme.positiveTextColor
                            }
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: modelData.subtitle
                            wrapMode: Text.WordWrap
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            text: i18nc("tradeoff", "Downside: %1", modelData.tradeoffWarning)
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            opacity: 0.8
                            wrapMode: Text.WordWrap
                            verticalAlignment: Text.AlignTop
                        }
                        QQC2.Button {
                            Layout.alignment: Qt.AlignRight
                            icon.name: isCurrent ? "checkmark" : "media-playback-start"
                            text: isCurrent ? i18nc("@action:button", "Reapply…") : i18nc("@action:button", "Apply…")
                            enabled: !Tune.busy
                            onClicked: {
                                page.previewId = modelData.id;
                                page.previewName = modelData.name;
                                page.previewTradeoff = modelData.tradeoffWarning;
                                page.previewCmd = modelData.commandPreview;
                                boostPreviewDialog.open();
                            }
                        }
                    }
                }
            }
        }

        // CPU & power
        FormCard.FormHeader {
            maximumWidth: width - 1 // align with full-width cards
            title: i18nc("@title:group", "CPU and Power")
        }
        FormCard.FormCard {
            maximumWidth: width - 1 // align with full-width cards
            FormCard.FormComboBoxDelegate {
                text: i18nc("@label:listbox", "Power profile")
                readonly property var profiles: ["power-saver", "balanced", "performance"]
                model: [i18nc("power", "Power saver"), i18nc("power", "Balanced"), i18nc("power", "Performance")]
                currentIndex: Math.max(0, profiles.indexOf(Tune.system.powerProfile ?? "balanced"))
                enabled: !Tune.busy
                onActivated: index => Tune.setPowerProfile(profiles[index])
            }
            FormCard.FormDelegateSeparator { visible: !!Tune.system.scxAvailable }
            FormCard.FormComboBoxDelegate {
                id: scxSchedCombo
                visible: !!Tune.system.scxAvailable
                text: i18nc("@label:listbox", "CPU scheduler")
                description: Tune.system.scxScheduler
                    ? i18nc("@info", "Decides which program uses the processor. In use: %1.", "scx_" + Tune.system.scxScheduler.toLowerCase())
                    : i18nc("@info", "Decides which program uses the processor. In use: kernel default.")
                readonly property var keys: ["none", "bpfland", "lavd", "cosmos", "flash"]
                model: [
                    i18nc("scx", "Kernel default"),
                    i18nc("scx", "scx_bpfland (general desktop use)"),
                    i18nc("scx", "scx_lavd (low latency, gaming)"),
                    i18nc("scx", "scx_cosmos (lightweight)"),
                    i18nc("scx", "scx_flash (fair deadlines)")
                ]
                currentIndex: page.currentSchedulerIndex()
                enabled: !Tune.busy
                onActivated: index => {
                    const sched = keys[index];
                    const mode = scxModeCombo.modeKeys[scxModeCombo.currentIndex];
                    scxSchedCombo.currentIndex = Qt.binding(() => page.currentSchedulerIndex());
                    page.askSwitchScheduler(sched, mode);
                }
            }
            FormCard.FormDelegateSeparator { visible: scxModeCombo.visible }
            FormCard.FormComboBoxDelegate {
                id: scxModeCombo
                visible: !!Tune.system.scxAvailable && !!Tune.system.scxScheduler
                text: i18nc("@label:listbox", "Scheduler mode")
                readonly property var modeKeys: ["auto", "gaming", "lowlatency", "powersave"]
                model: modeKeys.map(page.modeLabel)
                currentIndex: Math.max(0, modeKeys.indexOf((Tune.system.scxMode ?? "auto").toLowerCase()))
                enabled: !Tune.busy
                onActivated: index => {
                    const mode = modeKeys[index];
                    scxModeCombo.currentIndex = Qt.binding(() => Math.max(0, modeKeys.indexOf((Tune.system.scxMode ?? "auto").toLowerCase())));
                    page.askSwitchScheduler(scxSchedCombo.keys[page.currentSchedulerIndex()], mode);
                }
            }
        }

        // Memory
        FormCard.FormHeader {
            maximumWidth: width - 1 // align with full-width cards
            title: i18nc("@title:group", "Memory")
        }
        Kirigami.AbstractCard {
            Layout.fillWidth: true
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: i18nc("ram", "%1 available of %2", Tune.memoryBreakdown.availText || "—", Tune.memoryBreakdown.totalText || "—")
                    }
                    QQC2.Button {
                        flat: true
                        icon.name: "view-process-all"
                        text: i18nc("@action:button", "Heaviest Processes")
                        onClicked: applicationWindow().openSection("performance/processes")
                    }
                }
                StackedMemoryBar {
                    Layout.fillWidth: true
                    breakdown: Tune.memoryBreakdown
                }
            }
        }
        FormCard.FormCard {
            maximumWidth: width - 1 // align with full-width cards
            FormCard.FormComboBoxDelegate {
                id: swapCombo
                text: i18nc("@label:listbox", "Swappiness")
                description: i18nc("@info", "How early idle memory goes to the swap. Now: %1. Use 150 with zram and 60 without it.", Tune.system.swappiness ?? 60)
                readonly property var values: [60, 100, 150]
                model: [i18nc("swap", "60 (default)"), i18nc("swap", "100"), i18nc("swap", "150 (best with zram)")]
                currentIndex: Math.max(0, values.indexOf(Tune.system.swappiness ?? 60))
                displayText: values.indexOf(Tune.system.swappiness ?? 60) >= 0 ? currentText : String(Tune.system.swappiness ?? 60)
                enabled: !Tune.busy
                onActivated: index => {
                    const v = values[index];
                    swapCombo.currentIndex = Qt.binding(() => Math.max(0, values.indexOf(Tune.system.swappiness ?? 60)));
                    if (v !== (Tune.system.swappiness ?? 60)) {
                        page.askSwappiness(v);
                    }
                }
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                id: earlyoomSwitch
                text: i18nc("@option:check", "Freeze protection (earlyoom)")
                description: i18nc("@info", "When memory runs out, closes the program using the most memory before everything freezes. The desktop is protected.")
                checked: !!Tune.system.earlyoomActive && !!Tune.system.earlyoomProtectsWayland
                enabled: !Tune.busy
                onToggled: {
                    const nextVal = checked;
                    earlyoomSwitch.checked = Qt.binding(() => !!Tune.system.earlyoomActive && !!Tune.system.earlyoomProtectsWayland);
                    page.askAdminConfirm(
                        nextVal ? i18nc("@title:window", "Turn on the freeze protection?") : i18nc("@title:window", "Turn off the freeze protection?"),
                        nextVal ? i18nc("why", "Starts earlyoom now and at every boot, with the desktop protected.")
                                : i18nc("why", "Stops earlyoom and keeps it off at boot."),
                        nextVal ? i18nc("risk", "When memory runs out, the program using the most memory is closed, and anything not saved in it is lost.")
                                : i18nc("risk", "If memory runs out, the whole computer can freeze."),
                        nextVal ? "systemctl enable --now earlyoom.service (/etc/default/earlyoom)" : "systemctl disable --now earlyoom.service",
                        true,
                        () => Tune.setEarlyOomEnabled(nextVal, true));
                }
            }
        }

        // Background load
        FormCard.FormHeader {
            maximumWidth: width - 1 // align with full-width cards
            title: i18nc("@title:group", "In the background")
        }
        FormCard.FormCard {
            maximumWidth: width - 1 // align with full-width cards
            FormCard.FormButtonDelegate {
                text: Tune.system.balooExcludesDevDirs
                    ? i18nc("@action:button", "File search already skips build folders")
                    : i18nc("@action:button", "Skip build folders in the file search")
                description: i18nc("@info", "Leaves node_modules, build, target and .gradle out of the index, which now takes up %1.", Tune.system.balooIndexText ?? "—")
                icon.name: Tune.system.balooExcludesDevDirs ? "checkmark" : "preferences-desktop-baloo"
                enabled: !Tune.busy && !Tune.system.balooExcludesDevDirs
                onClicked: Tune.configureBalooExclusions()
            }
            FormCard.FormDelegateSeparator { visible: !!Tune.system.vaapiReady }
            FormCard.FormSwitchDelegate {
                visible: !!Tune.system.vaapiReady
                text: i18nc("@option:check", "Play browser videos on the GPU (VA-API)")
                description: i18nc("@info", "Saves power and keeps the computer cool. Applies to Firefox and Chromium. Driver: %1", Tune.system.vaapiDriver || "VA-API")
                checked: !!Tune.system.firefoxVaapiConfigured
                enabled: !Tune.busy
                onToggled: Tune.configureVaapi(checked, true)
            }
            FormCard.FormDelegateSeparator { visible: !!Tune.system.hasWifi }
            FormCard.FormSwitchDelegate {
                id: wifiPsSwitch
                visible: !!Tune.system.hasWifi
                text: i18nc("@option:check", "Turn off Wi-Fi power saving")
                description: i18nc("@info", "Avoids lag and packet loss on some Wi-Fi cards. Uses a little more battery.")
                checked: !!Tune.system.wifiPowersaveConfOff
                enabled: !Tune.busy
                onToggled: {
                    const disablePs = checked;
                    wifiPsSwitch.checked = Qt.binding(() => !!Tune.system.wifiPowersaveConfOff);
                    page.askAdminConfirm(
                        disablePs ? i18nc("@title:window", "Turn off Wi-Fi power saving?") : i18nc("@title:window", "Turn on Wi-Fi power saving?"),
                        disablePs ? i18nc("why", "Keeps the Wi-Fi card always at full power.")
                                  : i18nc("why", "Goes back to the system default."),
                        i18nc("risk", "The connection may drop for a moment."),
                        disablePs ? "/etc/NetworkManager/conf.d/wifi-powersave-off.conf: wifi.powersave = 2"
                                  : "rm /etc/NetworkManager/conf.d/wifi-powersave-off.conf",
                        true,
                        () => Tune.setWifiPowerSaveDisabled(disablePs));
                }
            }
        }
    }

    Kirigami.Dialog {
        id: boostPreviewDialog
        title: i18nc("@title:window", "Apply the %1 profile?", page.previewName)
        preferredWidth: Kirigami.Units.gridUnit * 32
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                icon.name: "media-playback-start"
                text: i18nc("@action:button", "Apply")
                onTriggered: {
                    boostPreviewDialog.close();
                    Tune.applyBoostProfile(page.previewId);
                }
            }
        ]

        ColumnLayout {
            spacing: Kirigami.Units.mediumSpacing
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: true
                type: Kirigami.MessageType.Information
                text: i18nc("tradeoff", "Downside: %1", page.previewTradeoff)
            }
            QQC2.Label {
                text: i18nc("preview", "Your current settings are saved first. What will run:")
                font.bold: true
            }
            QQC2.ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 8
                QQC2.TextArea {
                    readOnly: true
                    font.family: "monospace"
                    text: page.previewCmd
                    wrapMode: TextEdit.Wrap
                }
            }
        }
    }

    AdminConfirmDialog {
        id: adminConfirmDlg
    }
}
