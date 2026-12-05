// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

ColumnLayout {
    id: root
    property var breakdown: ({})
    spacing: Kirigami.Units.smallSpacing

    readonly property real activeRatio: Number(breakdown.activeRatio || 0)
    readonly property real cacheRatio: Number(breakdown.cacheRatio || 0)
    readonly property real freeRatio: Math.max(0, 1.0 - activeRatio - cacheRatio)

    readonly property color activeColor: Kirigami.Theme.highlightColor
    readonly property color cacheColor: Qt.alpha(Kirigami.Theme.highlightColor, 0.45)
    readonly property color freeColor: Qt.alpha(Kirigami.Theme.textColor, 0.16)

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 8
        radius: 4
        clip: true
        color: Qt.alpha(Kirigami.Theme.textColor, 0.12)
        border.width: 1
        border.color: Qt.alpha(Kirigami.Theme.textColor, 0.10)

        Row {
            anchors.fill: parent
            Rectangle {
                width: Math.max(0, Math.min(parent.width, parent.width * root.activeRatio))
                height: parent.height
                color: root.activeColor
            }
            Rectangle {
                width: Math.max(0, Math.min(parent.width - parent.children[0].width, parent.width * root.cacheRatio))
                height: parent.height
                color: root.cacheColor
            }
            Rectangle {
                width: Math.max(0, parent.width - parent.children[0].width - parent.children[1].width)
                height: parent.height
                color: root.freeColor
            }
        }
    }

    Flow {
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing

        RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Rectangle { width: 10; height: 10; radius: 2; color: root.activeColor }
            QQC2.Label {
                text: i18nc("memory", "In use: %1", root.breakdown.activeText || "—")
            }
        }
        RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Rectangle { width: 10; height: 10; radius: 2; color: root.cacheColor }
            QQC2.Label {
                text: i18nc("memory", "Cache, freed when needed: %1", root.breakdown.cacheText || "—")
            }
        }
        RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Rectangle { width: 10; height: 10; radius: 2; color: root.freeColor }
            QQC2.Label {
                text: i18nc("memory", "Free: %1", root.breakdown.freeText || "—")
            }
        }
        RowLayout {
            spacing: Kirigami.Units.smallSpacing
            visible: (root.breakdown.zramOrigText || "") !== ""
            Kirigami.Icon { source: "drive-harddisk"; implicitWidth: 12; implicitHeight: 12 }
            QQC2.Label {
                opacity: 0.85
                text: i18nc("memory", "Compressed: %1 in %2", root.breakdown.zramOrigText || "0 B", root.breakdown.zramComprText || "0 B")
            }
        }
    }
}
