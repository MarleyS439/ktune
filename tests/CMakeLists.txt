add_executable(coretest coretest.cpp)
target_link_libraries(coretest PRIVATE ktunecore Qt6::Test)
add_test(NAME coretest COMMAND coretest)

add_executable(apptest apptest.cpp)
target_compile_definitions(apptest PRIVATE KTUNE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(apptest PRIVATE ktuneapp Qt6::Test Qt6::QuickControls2 KF6::I18nQml)
add_test(NAME apptest COMMAND apptest)
set_tests_properties(apptest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
