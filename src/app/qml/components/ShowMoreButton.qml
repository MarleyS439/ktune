// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Long lists start short and grow on demand, so each page has a single scroll.
// Usage: model: items.slice(0, more.limit)
QQC2.Button {
    property int total: 0
    property int step: 10
    property int limit: step

    visible: total > limit
    flat: true
    Layout.alignment: Qt.AlignHCenter
    icon.name: "go-down"
    text: i18ncp("@action:button", "Show %1 more", "Show %1 more", Math.min(step, total - limit))
    onClicked: limit += step
}
