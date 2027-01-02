find_package(Qt6 REQUIRED COMPONENTS Test)

qt_add_executable(tst_imaging tst_imaging.cpp)
target_link_libraries(tst_imaging PRIVATE Qt6::Test espresso_imaging)
add_test(NAME tst_imaging COMMAND tst_imaging)

qt_add_executable(tst_photos tst_photos.cpp)
target_link_libraries(tst_photos PRIVATE Qt6::Test Qt6::Network espresso_photoservice espresso_system)
add_test(NAME tst_photos COMMAND tst_photos)

qt_add_executable(tst_system tst_system.cpp)
target_link_libraries(tst_system PRIVATE Qt6::Test espresso_system)
add_test(NAME tst_system COMMAND tst_system)
set_tests_properties(tst_system PROPERTIES ENVIRONMENT "ESPRESSO_WALLPAPER=/nonexistent")

qt_add_executable(tst_agenda tst_agenda.cpp)
target_link_libraries(tst_agenda PRIVATE Qt6::Test Qt6::HttpServer espresso_system)
add_test(NAME tst_agenda COMMAND tst_agenda)
set_tests_properties(tst_agenda PROPERTIES ENVIRONMENT "TZ=America/Argentina/Cordoba")

qt_add_executable(tst_ui tst_ui.cpp)
target_link_libraries(tst_ui PRIVATE Qt6::Test espresso_ui)
# The calendar math is a plain ES module; the test loads it from the source tree.
target_compile_definitions(tst_ui PRIVATE
    CALENDAR_MJS="${PROJECT_SOURCE_DIR}/src/app/pages/calendar.mjs")
add_test(NAME tst_ui COMMAND tst_ui)
# Needs a QGuiApplication but no display.
set_tests_properties(tst_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The real window and pages, offscreen, driven with synthetic touches.
qt_add_executable(tst_app tst_app.cpp)
target_link_libraries(tst_app PRIVATE Qt6::Test espresso_app espresso_appplugin espresso_photoservice)
add_test(NAME tst_app COMMAND tst_app)
# Software scene graph: no GPU needed (shader effects simply do not draw).
# No sysfs, weather or wallpaper: the backends report "not available"
# (and the weather never goes to the network).
set_tests_properties(tst_app PROPERTIES ENVIRONMENT
    "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;ESPRESSO_SYSFS_ROOT=/nonexistent;ESPRESSO_WEATHER_FILE=/nonexistent;ESPRESSO_WEATHER_URL=off;ESPRESSO_WALLPAPER=/nonexistent;ESPRESSO_PHOTOS=/nonexistent;ESPRESSO_PREFERENCES=/nonexistent/preferences.json;ESPRESSO_DRY_POWER=1;ESPRESSO_HOLIDAYS=/nonexistent;ESPRESSO_HOLIDAYS_URL=off;ESPRESSO_AGENDA_STATE=/nonexistent/agenda.json")
