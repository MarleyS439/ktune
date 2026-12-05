// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Result of a cleanup. The log opens by itself only when something went wrong.
Kirigami.Dialog {
    id: dlg
    property string summaryText: ""
    property string logText: ""
    property bool isError: false
    property bool dryRun: false

    title: dryRun ? i18nc("@title:window", "Simulation: nothing was changed")
         : isError ? i18nc("@title:window", "Cleanup finished with problems") : i18nc("@title:window", "Cleanup finished")
    preferredWidth: Kirigami.Units.gridUnit * 32
    standardButtons: Kirigami.Dialog.Close
    padding: Kirigami.Units.largeSpacing
    // The list of what would happen is the point of a simulation.
    onAboutToShow: detailsToggle.checked = isError || dryRun

    ColumnLayout {
        spacing: Kirigami.Units.mediumSpacing
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Icon {
                source: dlg.dryRun ? "system-run" : dlg.isError ? "dialog-warning" : "dialog-positive"
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                Layout.preferredHeight: Layout.preferredWidth
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: dlg.summaryText
                wrapMode: Text.WordWrap
            }
        }
        QQC2.Button {
            id: detailsToggle
            visible: dlg.logText !== ""
            flat: true
            checkable: true
            icon.name: checked ? "arrow-up" : "arrow-down"
            text: i18nc("@action:button", "Details")
        }
        QQC2.ScrollView {
            visible: detailsToggle.visible && detailsToggle.checked
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 14
            QQC2.TextArea {
                readOnly: true
                text: dlg.logText
                font.family: "monospace"
                wrapMode: TextEdit.Wrap
            }
        }
    }
}
