# EspressoClock: the executable. It owns the window and the pages, and links
# the static QML modules (their "plugin" targets register the types).
qt_add_executable(espresso-clock
    main.cpp
    signalwatcher.h signalwatcher.cpp
)

qt_add_qml_module(espresso-clock
    URI EspressoClock
    VERSION 1.0
    IMPORTS EspressoClock.Ui EspressoClock.System
    QML_FILES
        Main.qml
        pages/ClockPage.qml
        pages/PlaceholderPage.qml
        pages/SystemPage.qml
)

target_link_libraries(espresso-clock PRIVATE
    Qt6::Quick
    espresso_ui
    espresso_uiplugin
    espresso_systemplugin
)

install(TARGETS espresso-clock RUNTIME DESTINATION bin)
