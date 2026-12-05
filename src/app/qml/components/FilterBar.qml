// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Search, category chips and sorting for a list. The page owns the filtering;
// this component only holds what the user asked for.
ColumnLayout {
    id: bar

    property alias query: search.text
    property alias placeholderText: search.placeholderText

    // [{ key, label, count }]. The first one means "everything".
    property var categories: []
    property string category: categories.length > 0 ? categories[0].key : ""

    // [{ key, label }]
    property var sortOptions: []
    property string sortKey: sortOptions.length > 0 ? sortOptions[0].key : ""

    property int shown: 0
    property int total: 0

    // The main filter of a page answers to Ctrl+F.
    property bool primary: true

    // Further controls, shown between the search field and the sorting.
    property alias extraControls: extraRow.data
    property bool extraActive: false
    signal resetRequested()

    readonly property bool active: query.trim() !== "" || extraActive
        || (categories.length > 0 && category !== categories[0].key)

    function reset() {
        search.clear();
        if (categories.length > 0) {
            category = categories[0].key;
        }
        resetRequested();
    }

    Layout.fillWidth: true
    spacing: Kirigami.Units.smallSpacing

    RowLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing

        Kirigami.SearchField {
            id: search
            Layout.fillWidth: true
            Layout.minimumWidth: Kirigami.Units.gridUnit * 8
            focusSequences: bar.primary && bar.visible ? [StandardKey.Find] : []
            Keys.onEscapePressed: event => {
                event.accepted = text !== "";
                clear();
            }
        }

        RowLayout {
            id: extraRow
            spacing: Kirigami.Units.smallSpacing
            visible: children.length > 0
        }

        QQC2.ComboBox {
            id: sortCombo
            visible: bar.sortOptions.length > 1
            model: bar.sortOptions
            textRole: "label"
            valueRole: "key"
            Layout.preferredWidth: Kirigami.Units.gridUnit * 12
            Accessible.name: i18nc("@label:listbox", "Sort by")
            currentIndex: Math.max(0, bar.sortOptions.findIndex(o => o.key === bar.sortKey))
            onActivated: index => bar.sortKey = bar.sortOptions[index].key
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        visible: bar.categories.length > 0 || bar.active

        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing

            Repeater {
                // A plain number keeps the chips (and the keyboard focus) alive
                // when only the counts change.
                model: bar.categories.length
                FilterChip {
                    required property int index
                    readonly property var entry: bar.categories[index] ?? ({})
                    label: entry.label ?? ""
                    count: entry.count ?? -1
                    checked: bar.category === entry.key
                    onClicked: bar.category = entry.key
                }
            }
        }

        QQC2.Label {
            visible: bar.active
            text: i18nc("@info how many list items match the filter", "Showing %1 of %2", bar.shown, bar.total)
            font: Kirigami.Theme.smallFont
            opacity: 0.8
        }

        QQC2.ToolButton {
            visible: bar.active
            icon.name: "edit-clear-all"
            text: i18nc("@action:button", "Clear filters")
            onClicked: bar.reset()
        }
    }
}
