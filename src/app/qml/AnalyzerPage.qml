// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import app.ktune.backend
import "components"
import "components/ListTools.js" as ListTools

Kirigami.ScrollablePage {
    id: page
    title: i18nc("@title", "Disk Usage")

    // Device and type only fit in a wide window.
    readonly property bool wide: width > Kirigami.Units.gridUnit * 46
    property int tabIndex: 0
    readonly property bool showingDuplicates: tabIndex === 3
    readonly property var files: [Tune.topConsumers, Tune.devArtifacts, Tune.oldDownloads, []][tabIndex]
    property int minBytes: 0

    readonly property var visibleFiles: ListTools.sorted(files.filter(f =>
        inCategory(f, filter.category) && f.bytes >= minBytes && ListTools.matches(filter.query, [f.name, f.path])), filter.sortKey)
    readonly property var visibleDuplicates: ListTools.sorted(Tune.duplicateGroups.filter(g =>
        g.fileSize >= minBytes && ListTools.matches(filter.query, g.paths)), filter.sortKey === "name" ? "name" : "reclaimBytes")

    // Duplicate selection. Objects are replaced, not changed, so bindings update.
    property var dupKeeper: ({})   // group hash -> path of the copy that stays
    property var dupMarked: ({})   // path -> true for copies to move to the Trash
    property int dupScanMinBytes: 1024 * 1024
    property bool dupIncludeHidden: false

    readonly property var markedItems: {
        const out = [];
        for (const g of Tune.duplicateGroups) {
            const keeper = keeperOf(g);
            for (const f of g.files) {
                if (dupMarked[f.path] && f.path !== keeper && f.risk < 2) {
                    out.push({ path: f.path, keeper: keeper, bytes: g.fileSize });
                }
            }
        }
        return out;
    }
    readonly property real markedBytes: markedItems.reduce((sum, i) => sum + i.bytes, 0)

    Connections {
        target: Tune
        function onDuplicatesChanged() {
            // After a scan or a move to the Trash, start the choice again.
            page.dupMarked = {};
            page.dupKeeper = {};
        }
    }

    function keeperOf(group) {
        const chosen = dupKeeper[group.hash];
        return chosen && group.paths.indexOf(chosen) >= 0 ? chosen : group.keeperPath;
    }

    function setKeeper(group, path) {
        const k = Object.assign({}, dupKeeper);
        k[group.hash] = path;
        dupKeeper = k;
        if (dupMarked[path]) {
            setMarked(path, false);
        }
    }

    function setMarked(path, on) {
        const m = Object.assign({}, dupMarked);
        if (on) {
            m[path] = true;
        } else {
            delete m[path];
        }
        dupMarked = m;
    }

    // Marks every copy except the one that stays, in the given groups.
    function markExtras(groups) {
        const m = Object.assign({}, dupMarked);
        for (const g of groups) {
            const keeper = keeperOf(g);
            for (const f of g.files) {
                if (f.path !== keeper && f.risk < 2) {
                    m[f.path] = true;
                }
            }
        }
        dupMarked = m;
    }

    property alias filterBar: filter

    onTabIndexChanged: more.limit = more.step

    function inCategory(file, category) {
        return category === "folders" ? file.isDir : category === "files" ? !file.isDir : true;
    }

    function ageText(days) {
        return days <= 0 ? i18nc("age of a file", "changed today") : i18ncp("age of a file", "changed %1 day ago", "changed %1 days ago", days);
    }

    function scanSelected() {
        if (showingDuplicates) {
            Tune.scanDuplicates(rootField.text.trim(), dupScanMinBytes, dupIncludeHidden);
        } else {
            Tune.scanAnalyzer(rootField.text.trim());
        }
    }

    function askTrash(path, sizeText, risk, reason) {
        trashDialog.path = path;
        trashDialog.sizeText = sizeText;
        trashDialog.risk = risk ?? 0;
        trashDialog.reason = reason ?? "";
        trashDialog.open();
    }

    function explore(path) {
        rootField.text = path;
        subTabs.currentIndex = 0;
        Tune.scanAnalyzer(path);
    }

    actions: [
        Kirigami.Action {
            icon.name: "view-refresh"
            text: i18nc("@action:button", "Find Large Files")
            enabled: !Tune.busy
            onTriggered: {
                if (page.showingDuplicates) {
                    subTabs.currentIndex = 0;
                }
                Tune.scanAnalyzer(rootField.text.trim());
            }
        },
        Kirigami.Action {
            icon.name: "edit-copy"
            text: i18nc("@action:button", "Find Duplicates")
            enabled: !Tune.busy
            onTriggered: {
                subTabs.currentIndex = 3;
                page.scanSelected();
            }
        }
    ]

    footer: QQC2.ToolBar {
        visible: page.showingDuplicates && Tune.duplicateGroups.length > 0
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing
            QQC2.Label {
                Layout.fillWidth: true
                text: page.markedItems.length > 0
                    ? i18ncp("@info", "%1 copy selected · frees %2 when the Trash is emptied", "%1 copies selected · free %2 when the Trash is emptied",
                             page.markedItems.length, Tune.formatBytes(page.markedBytes))
                    : i18nc("@info", "Tick the copies to remove. The copy marked to stay is never touched.")
                elide: Text.ElideRight
            }
            QQC2.Button {
                icon.name: "edit-select-all"
                text: i18nc("@action:button", "Select Extra Copies")
                QQC2.ToolTip.text: i18nc("@info:tooltip", "Tick every copy except the one that stays, in the groups shown")
                QQC2.ToolTip.visible: hovered
                enabled: !Tune.busy
                onClicked: page.markExtras(page.visibleDuplicates)
            }
            QQC2.Button {
                icon.name: "edit-select-none"
                text: i18nc("@action:button", "Clear")
                enabled: page.markedItems.length > 0
                onClicked: page.dupMarked = {}
            }
            QQC2.Button {
                icon.name: "system-run"
                text: i18nc("@action:button", "Simulate")
                QQC2.ToolTip.text: i18nc("@info:tooltip", "Check the copies and show what would happen, without changing anything")
                QQC2.ToolTip.visible: hovered
                enabled: page.markedItems.length > 0 && !Tune.busy
                onClicked: Tune.trashDuplicates(page.markedItems, true)
            }
            QQC2.Button {
                icon.name: "user-trash"
                text: i18nc("@action:button", "Move to Trash…")
                enabled: page.markedItems.length > 0 && !Tune.busy
                onClicked: dupTrashDialog.open()
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.mediumSpacing

        // Partitions and how full they are
        Kirigami.Card {
            Layout.fillWidth: true
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading {
                        level: 3
                        text: i18nc("@title", "Partitions")
                        Layout.fillWidth: true
                    }
                }

                // Header
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 6.5; text: i18nc("col", "Folder"); font.bold: true; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.72 }
                    QQC2.Label { visible: page.wide; Layout.preferredWidth: Kirigami.Units.gridUnit * 10; text: i18nc("col", "Device"); font.bold: true; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.72 }
                    QQC2.Label { visible: page.wide; Layout.preferredWidth: Kirigami.Units.gridUnit * 3.5; text: i18nc("col", "Type"); font.bold: true; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.72 }
                    QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: i18nc("col", "Size"); font.bold: true; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.72; horizontalAlignment: Text.AlignRight }
                    QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: i18nc("col", "Free"); font.bold: true; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.72; horizontalAlignment: Text.AlignRight }
                    QQC2.Label { Layout.fillWidth: true; Layout.leftMargin: Kirigami.Units.largeSpacing; text: i18nc("col", "Usage"); font.bold: true; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.72 }
                    Item { Layout.preferredWidth: openFolderMetrics.implicitWidth } // matches the row's folder button
                    QQC2.ToolButton { id: openFolderMetrics; visible: false; icon.name: "document-open-folder" }
                }

                Kirigami.Separator { Layout.fillWidth: true }

                Repeater {
                    model: Tune.mounts
                    ColumnLayout {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: 3
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing
                            QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 6.5; text: modelData.mountPoint; font.bold: true; elide: Text.ElideRight }
                            QQC2.Label { visible: page.wide; Layout.preferredWidth: Kirigami.Units.gridUnit * 10; text: modelData.device; font.pointSize: Kirigami.Theme.smallFont.pointSize; color: Kirigami.Theme.textColor; opacity: 0.74; elide: Text.ElideMiddle }
                            QQC2.Label { visible: page.wide; Layout.preferredWidth: Kirigami.Units.gridUnit * 3.5; text: modelData.fsType; font.pointSize: Kirigami.Theme.smallFont.pointSize }
                            QQC2.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: modelData.totalText; font.pointSize: Kirigami.Theme.smallFont.pointSize; horizontalAlignment: Text.AlignRight }
                            QQC2.Label {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 5
                                text: modelData.freeText
                                font.bold: true
                                color: modelData.usedPercent >= 85 ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                                horizontalAlignment: Text.AlignRight
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.leftMargin: Kirigami.Units.largeSpacing
                                spacing: Kirigami.Units.smallSpacing
                                ThinBar {
                                    Layout.fillWidth: true
                                    barHeight: 6
                                    ratio: modelData.ratio
                                }
                                QQC2.Label {
                                    Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                                    text: modelData.usedPercent + "%"
                                    font.bold: true
                                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                                    horizontalAlignment: Text.AlignRight
                                    color: modelData.usedPercent >= 85 ? Kirigami.Theme.negativeTextColor : (modelData.usedPercent >= 70 ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.textColor)
                                }
                            }
                            QQC2.ToolButton {
                                icon.name: "document-open-folder"
                                QQC2.ToolTip.text: i18nc("@info:tooltip", "Open folder")
                                QQC2.ToolTip.visible: hovered
                                onClicked: Tune.revealInFileManager(modelData.mountPoint)
                            }
                        }
                        Kirigami.Separator {
                            Layout.fillWidth: true
                            visible: index < Tune.mounts.length - 1
                            opacity: 0.45
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            QQC2.Label { text: i18nc("@label:textbox", "Look in:") }
            QQC2.TextField {
                id: rootField
                Layout.fillWidth: true
                placeholderText: i18nc("@info:placeholder", "Your home folder")
                onAccepted: if (!Tune.busy) page.scanSelected()
            }
            QQC2.Button {
                icon.name: "document-open-folder"
                text: i18nc("@action:button", "Choose…")
                onClicked: folderDialog.open()
            }
        }

        QQC2.TabBar {
            id: subTabs
            Layout.fillWidth: true
            onCurrentIndexChanged: page.tabIndex = currentIndex
            QQC2.TabButton { text: Tune.analyzerScanned ? i18nc("@title:tab", "Largest (%1)", Tune.topConsumers.length) : i18nc("@title:tab", "Largest") }
            QQC2.TabButton { text: Tune.analyzerScanned ? i18nc("@title:tab", "Old builds (%1)", Tune.devArtifacts.length) : i18nc("@title:tab", "Old builds") }
            QQC2.TabButton { text: Tune.analyzerScanned ? i18nc("@title:tab", "Old downloads (%1)", Tune.oldDownloads.length) : i18nc("@title:tab", "Old downloads") }
            QQC2.TabButton { text: Tune.duplicatesScanned ? i18nc("@title:tab", "Duplicates (%1)", Tune.duplicateGroups.length) : i18nc("@title:tab", "Duplicates") }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: page.showingDuplicates
            spacing: Kirigami.Units.smallSpacing
            QQC2.Label { text: i18nc("@label:listbox", "Compare files over:") }
            QQC2.ComboBox {
                readonly property var sizes: [256 * 1024, 1024 * 1024, 10 * 1024 * 1024, 100 * 1024 * 1024]
                model: ["256 KiB", "1 MiB", "10 MiB", "100 MiB"]
                Accessible.name: i18nc("@label:listbox", "Smallest file to compare")
                currentIndex: Math.max(0, sizes.indexOf(page.dupScanMinBytes))
                onActivated: index => page.dupScanMinBytes = sizes[index]
            }
            QQC2.CheckBox {
                text: i18nc("@option:check", "Include hidden folders")
                checked: page.dupIncludeHidden
                onToggled: page.dupIncludeHidden = checked
                QQC2.ToolTip.text: i18nc("@info:tooltip", "Hidden folders hold programs' data. Program folders, caches, the Trash and backups are always left out.")
                QQC2.ToolTip.visible: hovered
            }
            Item { Layout.fillWidth: true }
            QQC2.Button {
                icon.name: "edit-find"
                text: Tune.duplicatesScanned ? i18nc("@action:button", "Search Again") : i18nc("@action:button", "Search")
                enabled: !Tune.busy
                onClicked: page.scanSelected()
            }
        }

        FilterBar {
            id: filter
            visible: total > 0
            placeholderText: i18nc("@info:placeholder", "Search by name or folder…")
            categories: page.showingDuplicates ? [] : [
                { key: "all", label: i18nc("filter", "All"), count: page.files.length },
                { key: "folders", label: i18nc("filter", "Folders"), count: ListTools.count(page.files, f => f.isDir) },
                { key: "files", label: i18nc("filter", "Files"), count: ListTools.count(page.files, f => !f.isDir) }
            ]
            sortOptions: page.showingDuplicates ? [
                { key: "bytes", label: i18nc("sort", "Most space to free") },
                { key: "name", label: i18nc("sort", "Name") }
            ] : [
                { key: "bytes", label: i18nc("sort", "Largest first") },
                { key: "ageDays", label: i18nc("sort", "Oldest first") },
                { key: "name", label: i18nc("sort", "Name") }
            ]
            sortKey: "bytes"
            shown: page.showingDuplicates ? page.visibleDuplicates.length : page.visibleFiles.length
            total: page.showingDuplicates ? Tune.duplicateGroups.length : page.files.length
            extraActive: page.minBytes > 0
            onResetRequested: page.minBytes = 0
            extraControls: QQC2.ComboBox {
                readonly property var sizes: [0, 10, 100, 1024].map(mib => mib * 1024 * 1024)
                model: [i18nc("size filter", "Any size"), i18nc("size filter", "Over 10 MiB"), i18nc("size filter", "Over 100 MiB"), i18nc("size filter", "Over 1 GiB")]
                Accessible.name: i18nc("@label:listbox", "Minimum size")
                currentIndex: Math.max(0, sizes.indexOf(page.minBytes))
                onActivated: index => page.minBytes = sizes[index]
            }
        }

        Repeater {
            model: page.showingDuplicates ? [] : page.visibleFiles.slice(0, more.limit)
            Kirigami.AbstractCard {
                id: fileCard
                required property var modelData
                Layout.fillWidth: true
                contentItem: RowLayout {
                    spacing: Kirigami.Units.mediumSpacing
                    Kirigami.Icon {
                        source: fileCard.modelData.iconName
                        fallback: "text-x-generic"
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        QQC2.Label { Layout.fillWidth: true; text: fileCard.modelData.name; font.bold: true; elide: Text.ElideMiddle }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: i18nc("folder of a file · its age", "%1 · %2", fileCard.modelData.path, page.ageText(fileCard.modelData.ageDays))
                            font: Kirigami.Theme.smallFont
                            opacity: 0.8
                            elide: Text.ElideMiddle
                        }
                    }
                    StatusBadge {
                        visible: (fileCard.modelData.risk ?? 0) === 2
                        text: i18nc("badge", "Protected")
                        badgeColor: Kirigami.Theme.neutralTextColor
                        tooltipText: fileCard.modelData.reason ?? ""
                    }
                    StatusBadge {
                        visible: (fileCard.modelData.risk ?? 0) === 1
                        text: i18nc("badge", "Careful")
                        badgeColor: Kirigami.Theme.neutralTextColor
                        tooltipText: fileCard.modelData.reason ?? ""
                    }
                    QQC2.Label { text: fileCard.modelData.sizeText; font.bold: true }
                    QQC2.ToolButton {
                        visible: fileCard.modelData.isDir
                        icon.name: "edit-find"
                        display: QQC2.AbstractButton.IconOnly
                        text: i18nc("@info:tooltip", "See what is inside")
                        enabled: !Tune.busy
                        QQC2.ToolTip.text: text
                        QQC2.ToolTip.visible: hovered
                        onClicked: page.explore(fileCard.modelData.path)
                    }
                    QQC2.ToolButton {
                        icon.name: "document-open-folder"
                        display: QQC2.AbstractButton.IconOnly
                        text: i18nc("@info:tooltip", "Open folder")
                        QQC2.ToolTip.text: text
                        QQC2.ToolTip.visible: hovered
                        onClicked: Tune.revealInFileManager(fileCard.modelData.path)
                    }
                    QQC2.ToolButton {
                        // Protected items keep the column aligned but cannot be removed.
                        opacity: (fileCard.modelData.risk ?? 0) < 2 ? 1 : 0
                        enabled: (fileCard.modelData.risk ?? 0) < 2 && !Tune.busy
                        icon.name: "user-trash"
                        display: QQC2.AbstractButton.IconOnly
                        text: i18nc("@info:tooltip", "Move to Trash…")
                        QQC2.ToolTip.text: text
                        QQC2.ToolTip.visible: hovered
                        onClicked: page.askTrash(fileCard.modelData.path, fileCard.modelData.sizeText, fileCard.modelData.risk, fileCard.modelData.reason)
                    }
                }
            }
        }

        Repeater {
            model: page.showingDuplicates ? page.visibleDuplicates.slice(0, more.limit) : []
            Kirigami.AbstractCard {
                id: groupCard
                required property var modelData
                readonly property string keeper: page.keeperOf(modelData)
                Layout.fillWidth: true
                contentItem: ColumnLayout {
                    spacing: 2
                    RowLayout {
                        Layout.fillWidth: true
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: groupCard.modelData.name
                            font.bold: true
                            elide: Text.ElideMiddle
                        }
                        QQC2.Label {
                            text: i18ncp("@info", "%1 copy of %2 · frees up to %3", "%1 copies of %2 · frees up to %3",
                                         groupCard.modelData.files.length, groupCard.modelData.sizeText, groupCard.modelData.reclaimText)
                            opacity: 0.8
                        }
                        QQC2.ToolButton {
                            icon.name: "edit-select-all"
                            display: QQC2.AbstractButton.IconOnly
                            text: i18nc("@info:tooltip", "Tick every copy except the one that stays")
                            QQC2.ToolTip.text: text
                            QQC2.ToolTip.visible: hovered
                            onClicked: page.markExtras([groupCard.modelData])
                        }
                    }
                    Repeater {
                        model: groupCard.modelData.files
                        RowLayout {
                            id: copyRow
                            required property var modelData
                            readonly property bool isKeeper: modelData.path === groupCard.keeper
                            readonly property bool isProtected: modelData.risk === 2
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing
                            QQC2.CheckBox {
                                enabled: !copyRow.isKeeper && !copyRow.isProtected && !Tune.busy
                                checked: !copyRow.isKeeper && !!page.dupMarked[copyRow.modelData.path]
                                onToggled: page.setMarked(copyRow.modelData.path, checked)
                                Accessible.name: i18nc("@option:check", "Move %1 to the Trash", copyRow.modelData.path)
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: copyRow.modelData.name
                                    elide: Text.ElideMiddle
                                    font.bold: copyRow.isKeeper
                                }
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: i18nc("folder · date changed", "%1 · %2", copyRow.modelData.dir, copyRow.modelData.modifiedText)
                                    font: Kirigami.Theme.smallFont
                                    opacity: 0.8
                                    elide: Text.ElideMiddle
                                }
                            }
                            StatusBadge {
                                visible: copyRow.isKeeper
                                text: copyRow.modelData.suggestedKeeper ? i18nc("badge, the copy to keep", "Stays (suggested)") : i18nc("badge, the copy to keep", "Stays")
                                badgeColor: Kirigami.Theme.positiveTextColor
                                tooltipText: copyRow.modelData.suggestedKeeper
                                    ? i18nc("@info:tooltip", "Suggested because it is in a personal folder, its name does not look like a copy, or it is the oldest.")
                                    : ""
                            }
                            StatusBadge {
                                visible: copyRow.modelData.risk > 0 && !copyRow.isKeeper
                                text: copyRow.isProtected ? i18nc("badge", "Protected") : i18nc("badge", "Careful")
                                badgeColor: Kirigami.Theme.neutralTextColor
                                tooltipText: copyRow.modelData.reason
                            }
                            QQC2.ToolButton {
                                // Same width on every row, so the columns line up.
                                opacity: copyRow.isKeeper ? 0 : 1
                                enabled: !copyRow.isKeeper && !Tune.busy
                                icon.name: "emblem-favorite"
                                display: QQC2.AbstractButton.IconOnly
                                text: i18nc("@info:tooltip", "Keep this copy instead")
                                QQC2.ToolTip.text: text
                                QQC2.ToolTip.visible: hovered
                                onClicked: page.setKeeper(groupCard.modelData, copyRow.modelData.path)
                            }
                            QQC2.ToolButton {
                                icon.name: "document-open-folder"
                                display: QQC2.AbstractButton.IconOnly
                                text: i18nc("@info:tooltip", "Open folder")
                                QQC2.ToolTip.text: text
                                QQC2.ToolTip.visible: hovered
                                onClicked: Tune.revealInFileManager(copyRow.modelData.path)
                            }
                        }
                    }
                }
            }
        }

        ShowMoreButton {
            id: more
            step: 30
            total: filter.shown
        }

        NoMatches { filter: filter }

        Kirigami.PlaceholderMessage {
            readonly property bool scanned: page.showingDuplicates ? Tune.duplicatesScanned : Tune.analyzerScanned
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.gridUnit * 2
            visible: filter.total === 0
            icon.name: Tune.busy ? "view-refresh" : scanned ? "checkmark" : page.showingDuplicates ? "edit-copy" : "drive-harddisk"
            text: Tune.busy ? i18nc("@info", "Scanning…")
                : page.showingDuplicates ? (scanned ? i18nc("@info", "No duplicate files found") : i18nc("@info", "Find identical files"))
                : !scanned ? i18nc("@info", "See what takes up the most space")
                : page.tabIndex === 1 ? i18nc("@info", "No build folders unused for more than 14 days")
                : page.tabIndex === 2 ? i18nc("@info", "No downloads older than 60 days")
                : i18nc("@info", "No large files found")
            explanation: Tune.busy || scanned ? ""
                : page.showingDuplicates ? i18nc("@info", "Compares the content of your files, byte by byte. Program folders, caches, builds, the Trash and backups are left out. It can take a few minutes.") : ""
            helpfulAction: Kirigami.Action {
                enabled: !Tune.busy && !(page.showingDuplicates ? Tune.duplicatesScanned : Tune.analyzerScanned)
                icon.name: "edit-find"
                text: i18nc("@action:button", "Start Scan")
                onTriggered: page.scanSelected()
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: i18nc("@title:window", "Choose the folder to analyze")
        onAccepted: {
            rootField.text = decodeURIComponent(String(selectedFolder).replace(/^file:\/\//, ""));
            page.scanSelected();
        }
    }

    Kirigami.PromptDialog {
        id: trashDialog
        property string path: ""
        property string sizeText: ""
        property int risk: 0
        property string reason: ""

        title: i18nc("@title:window", "Move to the Trash?")
        subtitle: risk > 0 && reason !== ""
            ? i18nc("@info", "%1 (%2)\n\nBe careful: %3", path, sizeText, reason)
            : i18nc("@info", "%1 (%2)\n\nThe space is only freed when you empty the Trash.", path, sizeText)
        dialogType: risk > 0 ? Kirigami.PromptDialog.Warning : Kirigami.PromptDialog.None
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                icon.name: "user-trash"
                text: i18nc("@action:button", "Move to Trash")
                onTriggered: {
                    trashDialog.close();
                    if (Tune.moveFileToTrash(trashDialog.path)) {
                        page.scanSelected();
                    }
                }
            }
        ]
    }

    Kirigami.PromptDialog {
        id: dupTrashDialog
        title: i18ncp("@title:window", "Move %1 copy to the Trash?", "Move %1 copies to the Trash?", page.markedItems.length)
        subtitle: i18nc("@info", "Each copy is compared again, byte by byte, with the copy that stays. A copy that changed or is in use is skipped. You can restore them from the Trash; %1 is freed when you empty it.",
                        Tune.formatBytes(page.markedBytes))
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                icon.name: "user-trash"
                text: i18nc("@action:button", "Move to Trash")
                onTriggered: {
                    dupTrashDialog.close();
                    Tune.trashDuplicates(page.markedItems, false);
                }
            }
        ]
    }
}
