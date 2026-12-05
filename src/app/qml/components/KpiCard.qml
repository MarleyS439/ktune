// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Kirigami.AbstractCard {
    id: card

    property string title: ""
    property string valueText: ""
    property string subtitleText: ""
    property string iconName: "speedometer"
    property real progress: -1.0
    property color accentColor: Kirigami.Theme.highlightColor
    property bool clickable: false
    property string tooltipText: ""
    signal activated()

    implicitHeight: Kirigami.Units.gridUnit * 7.2
    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.minimumHeight: implicitHeight
    showClickFeedback: clickable

    HoverHandler {
        id: cardHover
        cursorShape: card.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
    }

    MouseArea {
        anchors.fill: parent
        enabled: card.clickable
        cursorShape: card.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: card.activated()
    }

    QQC2.ToolTip.visible: cardHover.hovered && card.tooltipText !== ""
    QQC2.ToolTip.text: card.tooltipText

    contentItem: ColumnLayout {
        anchors.fill: parent
        spacing: Kirigami.Units.smallSpacing

        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Icon {
                source: card.iconName
                color: card.accentColor
                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                Layout.preferredHeight: Layout.preferredWidth
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: card.title
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                font.bold: true
                color: Kirigami.Theme.textColor
                opacity: 0.78
                elide: Text.ElideRight
            }
            Kirigami.Icon {
                visible: card.clickable
                source: "go-next"
                color: Kirigami.Theme.textColor
                opacity: cardHover.hovered ? 0.9 : 0.45
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Layout.preferredWidth
            }
        }

        QQC2.Label {
            Layout.fillWidth: true
            text: card.valueText
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.45
            font.bold: true
            color: card.accentColor
            elide: Text.ElideRight
        }

        QQC2.Label {
            Layout.fillWidth: true
            Layout.fillHeight: true
            text: card.subtitleText
            font.pointSize: Kirigami.Theme.smallFont.pointSize
            color: Kirigami.Theme.textColor
            opacity: 0.74
            elide: Text.ElideRight
            maximumLineCount: 2
            wrapMode: Text.WordWrap
            verticalAlignment: Text.AlignTop
        }

        // Fixed-height footer slot guarantees identical card height across any row
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 8
            ThinBar {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.right: parent.right
                visible: card.progress >= 0
                ratio: Math.max(0, Math.min(1, card.progress))
                barColor: card.accentColor
            }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.right: parent.right
                height: 2
                radius: 1
                visible: card.progress < 0
                color: Qt.alpha(card.accentColor, 0.28)
            }
        }
    }
}
