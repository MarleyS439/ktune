add_library(ktunecore STATIC
    types.h
    diskscanner.h diskscanner.cpp
    pathguard.h pathguard.cpp
    junkscanner.h junkscanner.cpp
    sysprobe.h sysprobe.cpp
    netprobe.h netprobe.cpp
    cleanengine.h cleanengine.cpp
    servicemanager.h servicemanager.cpp
    optimizer.h optimizer.cpp
    privilegeexec.h privilegeexec.cpp
    autopilot.h autopilot.cpp
    processmonitor.h processmonitor.cpp
    integritychecker.h integritychecker.cpp
    boostmanager.h boostmanager.cpp
    oshistory.h oshistory.cpp
    mockdata.h mockdata.cpp
)

target_compile_definitions(ktunecore PRIVATE TRANSLATION_DOMAIN="ktune")
target_include_directories(ktunecore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ktunecore PUBLIC
    Qt6::Core Qt6::Concurrent Qt6::Network
    KF6::CoreAddons KF6::ConfigCore KF6::I18n KF6::Notifications
)
