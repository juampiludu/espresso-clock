find_package(Qt6 REQUIRED COMPONENTS Test)

qt_add_executable(tst_system tst_system.cpp)
target_link_libraries(tst_system PRIVATE Qt6::Test espresso_system)
add_test(NAME tst_system COMMAND tst_system)

qt_add_executable(tst_ui tst_ui.cpp)
target_link_libraries(tst_ui PRIVATE Qt6::Test espresso_ui)
# The calendar math is a plain ES module; the test loads it from the source tree.
target_compile_definitions(tst_ui PRIVATE
    CALENDAR_MJS="${PROJECT_SOURCE_DIR}/src/app/pages/calendar.mjs")
add_test(NAME tst_ui COMMAND tst_ui)
# Needs a QGuiApplication but no display.
set_tests_properties(tst_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
