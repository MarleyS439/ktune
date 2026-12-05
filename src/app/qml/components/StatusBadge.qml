// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

Rectangle {
    id: badge
    property string text: ""
    // Use positive/neutral/negative for states; the default is plain information.
    property color badgeColor: Kirigami.Theme.textColor
    property bool clickable: false
    property string tooltipText: ""
    signal activated()

    implicitWidth: lbl.implicitWidth + 14
    implicitHeight: lbl.implicitHeight + 6
    radius: height / 2
    color: Qt.alpha(badgeColor, hoverHandler.hovered && clickable ? 0.28 : 0.16)
    border.width: 1
    border.color: Qt.alpha(badgeColor, hoverHandler.hovered && clickable ? 0.75 : 0.45)

    HoverHandler {
        id: hoverHandler
        cursorShape: badge.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
    }

    MouseArea {
        anchors.fill: parent
        enabled: badge.clickable
        cursorShape: badge.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: badge.activated()
    }

    QQC2.ToolTip.visible: hoverHandler.hovered && badge.tooltipText !== ""
    QQC2.ToolTip.text: badge.tooltipText

    QQC2.Label {
        id: lbl
        anchors.centerIn: parent
        text: badge.text
        font.pointSize: Kirigami.Theme.smallFont.pointSize
        font.bold: true
        color: badge.badgeColor
    }
}
