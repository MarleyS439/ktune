// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

// One choice of a single-selection filter, with the number of matching items.
T.AbstractButton {
    id: chip

    property string label: ""
    property int count: -1

    text: count >= 0 ? i18nc("filter name and number of items", "%1 (%2)", label, count) : label
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    padding: Kirigami.Units.smallSpacing
    leftPadding: Kirigami.Units.largeSpacing
    rightPadding: Kirigami.Units.largeSpacing
    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding

    Accessible.role: Accessible.RadioButton
    Accessible.name: text
    Accessible.checked: checked

    contentItem: Text {
        text: chip.text
        textFormat: Text.PlainText
        font: Kirigami.Theme.defaultFont
        color: chip.checked ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    background: Rectangle {
        radius: height / 2
        color: chip.checked ? Kirigami.Theme.highlightColor
            : Qt.alpha(Kirigami.Theme.textColor, chip.down ? 0.2 : chip.hovered ? 0.14 : 0.07)
        border.width: chip.visualFocus ? 2 : 1
        border.color: chip.visualFocus ? Kirigami.Theme.focusColor
            : chip.checked ? Kirigami.Theme.highlightColor : Qt.alpha(Kirigami.Theme.textColor, 0.2)
    }
}
