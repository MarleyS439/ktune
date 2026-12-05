// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root
    property real ratio: 0.0
    property color barColor: {
        if (ratio >= 0.90) return Kirigami.Theme.negativeTextColor
        if (ratio >= 0.75) return Kirigami.Theme.neutralTextColor
        return Kirigami.Theme.highlightColor
    }
    property int barHeight: 6

    implicitHeight: barHeight
    implicitWidth: 120
    Layout.preferredHeight: barHeight

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: Qt.alpha(Kirigami.Theme.textColor, 0.14)
        border.width: 1
        border.color: Qt.alpha(Kirigami.Theme.textColor, 0.08)

        Rectangle {
            anchors {
                left: parent.left
                top: parent.top
                bottom: parent.bottom
            }
            width: Math.max(root.ratio > 0 ? parent.height : 0,
                            Math.min(1.0, Math.max(0.0, root.ratio)) * parent.width)
            radius: height / 2
            color: root.barColor

            Behavior on width {
                NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
            }
        }
    }
}
