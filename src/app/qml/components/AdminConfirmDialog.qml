// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Kirigami.Dialog {
    id: dlg

    property string actionTitle: ""
    property string whyText: ""
    property string riskText: ""
    property string commandText: ""
    property bool requiresSudo: true
    property var onConfirmCallback: null

    signal confirmed()

    title: actionTitle || i18nc("@title:window", "Confirm change")
    preferredWidth: Kirigami.Units.gridUnit * 32
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel

    customFooterActions: [
        Kirigami.Action {
            icon.name: dlg.requiresSudo ? "dialog-password" : "checkmark"
            text: dlg.requiresSudo ? i18nc("@action:button", "Continue…") : i18nc("@action:button", "Continue")
            onTriggered: {
                dlg.close();
                dlg.confirmed();
                if (typeof dlg.onConfirmCallback === "function") {
                    dlg.onConfirmCallback();
                }
            }
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.mediumSpacing

        QQC2.Label {
            Layout.fillWidth: true
            visible: dlg.whyText !== ""
            text: dlg.whyText
            wrapMode: Text.WordWrap
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: dlg.riskText !== ""
            type: Kirigami.MessageType.Warning
            text: dlg.riskText
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: dlg.commandText !== ""
            spacing: 4
            QQC2.Label {
                text: i18nc("cmd", "What will run:")
                font.bold: true
                font.pointSize: Kirigami.Theme.smallFont.pointSize
            }
            QQC2.TextArea {
                Layout.fillWidth: true
                readOnly: true
                font.family: "monospace"
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                text: dlg.commandText
                wrapMode: TextEdit.Wrap
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: dlg.requiresSudo
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Icon {
                source: "dialog-password"
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Layout.preferredWidth
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: i18nc("@info", "Your password will be requested next.")
                opacity: 0.8
                wrapMode: Text.WordWrap
            }
        }
    }
}
