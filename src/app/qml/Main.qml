// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.statefulapp as StatefulApp
import app.ktune.backend
import "components"

StatefulApp.StatefulWindow {
    id: root
    windowName: "Main"

    minimumWidth: Kirigami.Units.gridUnit * 50
    minimumHeight: Kirigami.Units.gridUnit * 34
    width: Kirigami.Units.gridUnit * 72
    height: Kirigami.Units.gridUnit * 45
    title: i18nc("@title:window", "%1 — KTune", currentSectionData.label)
    color: Kirigami.Theme.backgroundColor

    // Five sections; a section with several pages shows them as tabs under
    // its title. Ids are used by openSection("section") and
    // openSection("section/page"), also from the backend's health actions.
    readonly property var sections: [
        { id: "overview", label: i18nc("@title", "Overview"), icon: "go-home",
          pages: [{ id: "main", label: "", source: "OverviewPage.qml" }] },
        { id: "storage", label: i18nc("@title", "Storage"), icon: "drive-harddisk",
          pages: [{ id: "cleanup", label: i18nc("@title:tab", "Cleanup"), source: "CleanerPage.qml" },
                  { id: "usage", label: i18nc("@title:tab", "Disk usage"), source: "AnalyzerPage.qml" }] },
        { id: "performance", label: i18nc("@title", "Performance"), icon: "speedometer",
          pages: [{ id: "tuning", label: i18nc("@title:tab", "Tuning"), source: "PerformancePage.qml" },
                  { id: "processes", label: i18nc("@title:tab", "Processes"), source: "ProcessesPage.qml" }] },
        { id: "startup", label: i18nc("@title", "Startup"), icon: "system-run-symbolic",
          pages: [{ id: "main", label: "", source: "StartupPage.qml" }] },
        { id: "diagnostics", label: i18nc("@title", "Diagnostics"), icon: "tools-report-bug",
          pages: [{ id: "health", label: i18nc("@title:tab", "System health"), source: "DiagnosticsPage.qml" },
                  { id: "history", label: i18nc("@title:tab", "History and automation"), source: "HistoryPage.qml" }] }
    ]

    // Every page in one flat list, so a single StackLayout can hold them.
    readonly property var flatPages: {
        const out = [];
        for (const sec of sections) {
            for (const pg of sec.pages) {
                out.push({ key: sec.id + "/" + pg.id, source: pg.source });
            }
        }
        return out;
    }

    property string currentSection: "overview"
    property var currentSubPage: ({}) // section id -> page id
    property var openedPages: ({ "overview/main": true })

    readonly property var currentSectionData: sections.find(s => s.id === currentSection) ?? sections[0]
    readonly property string currentPageId: currentSubPage[currentSection] ?? currentSectionData.pages[0].id
    readonly property string currentKey: currentSection + "/" + currentPageId
    readonly property int currentFlatIndex: Math.max(0, flatPages.findIndex(p => p.key === currentKey))

    // Pages live in Loaders outside a PageRow, so their actions are shown by
    // the header bar below.
    readonly property var currentPage: {
        const loader = pageRepeater.count > currentFlatIndex ? pageRepeater.itemAt(currentFlatIndex) : null;
        return loader && loader.status === Loader.Ready ? loader.item : null;
    }

    onCurrentKeyChanged: {
        if (!openedPages[currentKey]) {
            const opened = Object.assign({}, openedPages);
            opened[currentKey] = true;
            openedPages = opened;
        }
    }

    // Accepts "section" or "section/page".
    function openSection(target) {
        const parts = String(target).split("/");
        const sec = sections.find(s => s.id === parts[0]);
        if (!sec) {
            return;
        }
        if (parts.length > 1 && sec.pages.some(p => p.id === parts[1])) {
            const subs = Object.assign({}, currentSubPage);
            subs[sec.id] = parts[1];
            currentSubPage = subs;
        }
        currentSection = sec.id;
        loadPageDataIfNeeded();
    }

    function openSubPage(pageId) {
        openSection(currentSection + "/" + pageId);
    }

    // Some tools are only sampled when their page is first shown.
    function loadPageDataIfNeeded() {
        if (Tune.busy) {
            return;
        }
        if (currentKey === "storage/usage" && !Tune.analyzerScanned) {
            Tune.scanAnalyzer();
        } else if (currentKey === "performance/processes" && Tune.processes.length === 0) {
            Tune.refreshProcesses("rss");
        } else if (currentKey === "startup/main" && Tune.startupItems.length === 0) {
            Tune.refreshStartup();
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            sections: root.sections
            currentSection: root.currentSection
            onSectionChosen: sectionId => root.openSection(sectionId)
        }

        Kirigami.Separator {
            Layout.fillHeight: true
            Layout.preferredWidth: 1
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Tune.showMockNotice ? Kirigami.Units.smallSpacing : 0
                visible: Tune.showMockNotice
                type: Kirigami.MessageType.Information
                text: i18nc("mock", "Simulation: the data is made up and nothing in your system is changed.")
            }

            QQC2.ToolBar {
                Layout.fillWidth: true
                position: QQC2.ToolBar.Header
                contentItem: ColumnLayout {
                    spacing: 0
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.largeSpacing
                        Kirigami.Heading {
                            level: 2
                            text: root.currentSectionData.label
                            elide: Text.ElideRight
                            // Keep the title whole; actions collapse into the
                            // overflow menu first when space runs out.
                            Layout.preferredWidth: implicitWidth
                            Layout.minimumWidth: Math.min(implicitWidth, Kirigami.Units.gridUnit * 12)
                            Layout.leftMargin: Kirigami.Units.smallSpacing
                        }
                        Kirigami.ActionToolBar {
                            Layout.fillWidth: true
                            Layout.minimumWidth: Kirigami.Units.gridUnit * 3
                            alignment: Qt.AlignRight
                            actions: root.currentPage ? root.currentPage.actions : []
                        }
                    }
                    // One tab bar per multi-page section, so a bar's model
                    // never changes (an empty TabBar errors in the style).
                    Repeater {
                        model: root.sections.filter(sec => sec.pages.length > 1)
                        QQC2.TabBar {
                            id: subTabs
                            required property var modelData
                            readonly property var sectionData: modelData
                            visible: root.currentSection === sectionData.id
                            Layout.topMargin: Kirigami.Units.smallSpacing
                            currentIndex: Math.max(0, sectionData.pages.findIndex(p => p.id === (root.currentSubPage[sectionData.id] ?? sectionData.pages[0].id)))
                            Repeater {
                                model: subTabs.sectionData.pages
                                QQC2.TabButton {
                                    required property var modelData
                                    text: modelData.label
                                    width: implicitWidth
                                    onClicked: root.openSection(subTabs.sectionData.id + "/" + modelData.id)
                                }
                            }
                        }
                    }
                }
            }

            // Result of the last action. Good news leaves by itself; warnings
            // and errors stay until they are closed.
            Kirigami.InlineMessage {
                id: resultMessage
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: false
                showCloseButton: true
                onVisibleChanged: if (!visible) Tune.clearBanner()

                Timer {
                    id: resultTimer
                    interval: 8000
                    onTriggered: resultMessage.visible = false
                }
            }

            StackLayout {
                id: sectionStack
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: root.currentFlatIndex

                Repeater {
                    id: pageRepeater
                    model: root.flatPages
                    // Pages are created on first visit and kept afterwards.
                    Loader {
                        required property var modelData
                        active: root.openedPages[modelData.key] === true
                        source: Qt.resolvedUrl(modelData.source)
                    }
                }
            }
        }
    }

    footer: QQC2.ToolBar {
        visible: Tune.busy
        position: QQC2.ToolBar.Footer
        contentItem: RowLayout {
            spacing: Kirigami.Units.mediumSpacing
            QQC2.BusyIndicator {
                running: Tune.busy
                implicitWidth: Kirigami.Units.iconSizes.smallMedium
                implicitHeight: implicitWidth
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: Tune.busyMessage
                elide: Text.ElideRight
            }
            QQC2.ToolButton {
                visible: Tune.busyCancellable
                icon.name: "dialog-cancel"
                text: i18nc("@action:button", "Cancel")
                onClicked: Tune.cancelScan()
            }
        }
    }

    Connections {
        target: Tune
        function onCleanFinished(ok, summary, log, dryRun) {
            reportDialog.isError = !ok;
            reportDialog.dryRun = dryRun ?? false;
            reportDialog.summaryText = summary;
            reportDialog.logText = log;
            reportDialog.open();
        }
        function onBannerChanged() {
            if (Tune.lastBannerMessage === "") {
                return;
            }
            resultMessage.text = Tune.lastBannerMessage;
            resultMessage.type = {
                positive: Kirigami.MessageType.Positive,
                warning: Kirigami.MessageType.Warning,
                error: Kirigami.MessageType.Error
            }[Tune.lastBannerType] ?? Kirigami.MessageType.Information;
            resultMessage.visible = true;
            if (Tune.lastBannerType === "warning" || Tune.lastBannerType === "error") {
                resultTimer.stop();
            } else {
                resultTimer.restart();
            }
        }
        function onNavigateRequested(sectionId) {
            root.openSection(sectionId);
        }
    }

    ExecLogDialog {
        id: reportDialog
    }
}
