# EspressoClock.Ui: the design system (tokens, fonts, icons) and reusable
# components. Mostly QML, plus IconProvider (C++), which renders the SVG icons.
qt_add_library(espresso_ui STATIC)

set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

set(ICONS
    apps bolt calendar clock cloud fog image info keyboard moon pin power rain
    restart settings snow storm sun terminal weather wifi wifi-off
)
list(TRANSFORM ICONS PREPEND "icons/")
list(TRANSFORM ICONS APPEND ".svg")

qt_add_qml_module(espresso_ui
    URI EspressoClock.Ui
    VERSION 1.0
    IMPORTS EspressoClock.System
    SOURCES
        iconprovider.h iconprovider.cpp
    QML_FILES
        Theme.qml
        Icon.qml
        IconButton.qml
        Card.qml
        TabBar.qml
        StatusBar.qml
        WeatherStrip.qml
    RESOURCES
        ${ICONS}
        fonts/Outfit-Variable.ttf
        fonts/OFL.txt
)

target_include_directories(espresso_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(espresso_ui PUBLIC Qt6::Quick Qt6::Svg PRIVATE espresso_system)
