# EspressoClock.System: C++ objects that talk to the OS (time, battery, ...)
# and are exposed to QML as singletons.
qt_add_library(espresso_system STATIC)

qt_add_qml_module(espresso_system
    URI EspressoClock.System
    VERSION 1.0
    SOURCES
        clock.h clock.cpp
        timeformat.h
        battery.h battery.cpp
        weather.h weather.cpp
        openmeteo.h openmeteo.cpp
        weatherfetcher.h weatherfetcher.cpp
        wallpaper.h wallpaper.cpp
        photos.h photos.cpp
        agenda.h agenda.cpp
        holidaycalendar.h holidaycalendar.cpp
        holidayfetcher.h holidayfetcher.cpp
        backlight.h backlight.cpp
        orientation.h orientation.cpp
        power.h power.cpp
        powerbutton.h powerbutton.cpp
        preferences.h preferences.cpp
        network.h network.cpp
        systeminfo.h systeminfo.cpp
        sysfsutil.h
)

target_include_directories(espresso_system PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(espresso_system PUBLIC Qt6::Core Qt6::Gui Qt6::Qml Qt6::DBus Qt6::Network Qt6::Concurrent espresso_imaging espresso_agenda)
