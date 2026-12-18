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
        LevelSlider.qml
    RESOURCES
        ${ICONS}
        fonts/Outfit-Variable.ttf
        fonts/OFL.txt
)

# GLSL 440 source, compiled with qsb into the variants Qt needs: GLSL ES 100
# for the SGX540 (GLES 2.0) and desktop GLSL for the PC.
qt_add_shaders(espresso_ui "espresso_ui_shaders"
    PREFIX "/qt/qml/EspressoClock/Ui"
    GLSL "100es,120,150"
    FILES shaders/tint.frag
)

target_include_directories(espresso_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(espresso_ui PUBLIC Qt6::Quick Qt6::Svg PRIVATE espresso_system)
