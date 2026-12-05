// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import app.ktune.backend
import "components"

Rectangle {
    id: bar
    property string currentSection: "dashboard"
    signal sectionChosen(string sectionId)

    implicitWidth: Kirigami.Units.gridUnit * 14
    Layout.preferredWidth: implicitWidth
    Layout.minimumWidth: implicitWidth
    Layout.maximumWidth: implicitWidth
    Layout.fillHeight: true
    color: Kirigami.Theme.backgroundColor

    property var sections: []
    // Short live status shown next to each section.
    function badgeFor(sectionId) {
        switch (sectionId) {
        case "overview": return Tune.system.fullProbe ? (Tune.system.healthScore ?? 0) + "%" : "";
        case "storage": return Tune.totalReclaimableBytes > 0 ? Tune.totalReclaimableText : "";
        case "performance": return Tune.system.ramTotalText ? i18nc("sidebar badge, memory in use", "RAM %1%", Math.round((Tune.system.ramRatio ?? 0) * 100)) : "";
        case "startup": return (Tune.system.bootTotalSecs ?? 0) > 0 ? Tune.system.bootTotalText : "";
        case "diagnostics": return Tune.osActiveChangeCount > 0 ? i18ncp("sidebar badge", "%1 change", "%1 changes", Tune.osActiveChangeCount) : "";
        }
        return "";
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Kirigami.Units.smallSpacing
        spacing: Kirigami.Units.smallSpacing

        // Brand Header
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Icon {
                source: "io.github.marleys439.ktune"
                fallback: "preferences-system"
                Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                Layout.preferredHeight: Layout.preferredWidth
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                QQC2.Label {
                    text: i18n("KTune")
                    font.bold: true
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                    color: Kirigami.Theme.textColor
                }
                QQC2.Label {
                    text: Tune.showMockNotice ? i18nc("sidebar subtitle", "Simulation mode") : i18nc("sidebar subtitle", "Storage & Performance")
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    color: Tune.showMockNotice ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.textColor
                    opacity: Tune.showMockNotice ? 1.0 : 0.74
                }
            }
        }

        Kirigami.Separator { Layout.fillWidth: true }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 2
            model: bar.sections
            delegate: QQC2.ItemDelegate {
                id: navDelegate
                required property var modelData
                readonly property bool isSelected: bar.currentSection === modelData.id
                width: ListView.view.width
                highlighted: isSelected
                onClicked: bar.sectionChosen(modelData.id)
                Accessible.name: modelData.label

                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        source: modelData.icon
                        color: navDelegate.isSelected ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: modelData.label
                        elide: Text.ElideRight
                        font.bold: navDelegate.isSelected
                        color: navDelegate.isSelected ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                    }
                    QQC2.Label {
                        readonly property string badge: bar.badgeFor(modelData.id)
                        visible: badge !== ""
                        text: badge
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        font.bold: navDelegate.isSelected
                        color: navDelegate.isSelected ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                        opacity: navDelegate.isSelected ? 0.96 : 0.76
                    }
                }
            }
        }
    }
}
