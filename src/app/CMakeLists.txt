add_library(ktuneapp STATIC
    tunecontroller.h tunecontroller.cpp
)

target_compile_definitions(ktuneapp PRIVATE TRANSLATION_DOMAIN="ktune")
target_include_directories(ktuneapp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ktuneapp PUBLIC
    ktunecore
    Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::Concurrent
    KF6::CoreAddons KF6::ConfigCore KF6::I18n KF6::Notifications
    KF6::ColorScheme
    KirigamiAddonsStatefulApp
)

add_executable(ktune main.cpp icons.qrc)
target_compile_definitions(ktune PRIVATE
    TRANSLATION_DOMAIN="ktune"
    KTUNE_VERSION="${PROJECT_VERSION}"
)

qt_add_qml_module(ktune
    URI app.ktune
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/Sidebar.qml
        qml/OverviewPage.qml
        qml/CleanerPage.qml
        qml/AnalyzerPage.qml
        qml/PerformancePage.qml
        qml/ProcessesPage.qml
        qml/StartupPage.qml
        qml/DiagnosticsPage.qml
        qml/HistoryPage.qml
        qml/components/KpiCard.qml
        qml/components/ThinBar.qml
        qml/components/StackedMemoryBar.qml
        qml/components/StatusBadge.qml
        qml/components/ExecLogDialog.qml
        qml/components/FilterBar.qml
        qml/components/FilterChip.qml
        qml/components/ListTools.js
        qml/components/NoMatches.qml
        qml/components/ShowMoreButton.qml
        qml/components/AdminConfirmDialog.qml
)

target_link_libraries(ktune PRIVATE
    ktuneapp
    Qt6::QuickControls2
    KF6::I18nQml KF6::DBusAddons KF6::Crash
)

install(TARGETS ktune ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
