// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Shown instead of a list when the filter hides every item.
Kirigami.PlaceholderMessage {
    id: root
    required property FilterBar filter

    visible: filter.active && filter.shown === 0 && filter.total > 0
    Layout.fillWidth: true
    Layout.margins: Kirigami.Units.largeSpacing
    icon.name: "edit-find"
    text: i18nc("@info", "No item matches the filter")
    explanation: i18ncp("@info", "There is %1 hidden item.", "There are %1 hidden items.", filter.total)
    helpfulAction: Kirigami.Action {
        icon.name: "edit-clear-all"
        text: i18nc("@action:button", "Clear filters")
        onTriggered: root.filter.reset()
    }
}
