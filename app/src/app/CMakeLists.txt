# EspressoClock: the window and the pages, as a static QML module, so the
# integration tests (tests/tst_app.cpp) can load the real Main.qml.
qt_add_library(espresso_app STATIC)

qt_add_qml_module(espresso_app
    URI EspressoClock
    VERSION 1.0
    IMPORTS EspressoClock.Ui EspressoClock.System
    QML_FILES
        Main.qml
        QuickPanel.qml
        DischargeNotice.qml
        ReminderNotice.qml
        PowerDialog.qml
        pages/ClockPage.qml
        pages/TodayChips.qml
        pages/WeatherPage.qml
        pages/CalendarPage.qml
        pages/calendar.mjs
        pages/SettingsTab.qml
        pages/SettingsScreen.qml
        pages/SettingsWifi.qml
        pages/SettingsDisplay.qml
        pages/SettingsColors.qml
        pages/SettingsBattery.qml
        pages/SettingsTime.qml
        pages/SettingsWeather.qml
        pages/SettingsAbout.qml
        pages/PhotosScreen.qml
        pages/PhotosAdd.qml
        pages/PhotoDetail.qml
)

# The static QML modules' "plugin" targets register their types when linked.
target_link_libraries(espresso_app PUBLIC
    Qt6::Quick
    espresso_ui
    espresso_uiplugin
    espresso_systemplugin
)

# The executable: process setup only (signals, dev switches, screenshots).
qt_add_executable(espresso-clock
    main.cpp
    signalwatcher.h signalwatcher.cpp
)
target_link_libraries(espresso-clock PRIVATE espresso_app espresso_appplugin)
target_compile_definitions(espresso-clock PRIVATE ESPRESSO_VERSION="${PROJECT_VERSION}")

install(TARGETS espresso-clock RUNTIME DESTINATION bin)
