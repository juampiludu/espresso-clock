# EspressoClock.Ui: the design system (tokens, fonts, icons) and reusable
# components. Mostly QML, plus the image providers (C++): SVG icons, the blurred
# photo of the backdrop, QR codes and pictures with round corners. FrozenBlur
# blurs a still of the screen behind a dialog, once, on the GPU.
qt_add_library(espresso_ui STATIC)

set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

set(ICONS
    alert arrow-left battery battery-alert battery-full battery-level battery-thermo bell bolt cake calendar check chevron-left chevron-right clock cloud cloud-off download
    drop edit fog gauge image info lock moon more next-photo palette phone pin plus power rain restart
    plug plug-off rotate saver screen-off sdcard settings snow storm sun sunrise terminal thermometer trash umbrella weather wifi
    wifi-off wind wrench
)
list(TRANSFORM ICONS PREPEND "icons/")
list(TRANSFORM ICONS APPEND ".svg")

qt_add_qml_module(espresso_ui
    URI EspressoClock.Ui
    VERSION 1.0
    IMPORTS EspressoClock.System
    SOURCES
        iconprovider.h iconprovider.cpp
        frostprovider.h frostprovider.cpp
        qrcode.h qrcode.cpp
        qrprovider.h qrprovider.cpp
        roundedprovider.h roundedprovider.cpp
        imageproviders.h imageproviders.cpp
        palettes.h palettes.cpp
    QML_FILES
        Theme.qml
        Icon.qml
        IconButton.qml
        LabeledButton.qml
        Card.qml
        TabBar.qml
        StatusBar.qml
        Backdrop.qml
        FadingImage.qml
        WeatherCard.qml
        PillSlider.qml
        InfoPill.qml
        NoticePill.qml
        ScrollMark.qml
        SettingHeader.qml
        SettingLabel.qml
        SettingRow.qml
        FrozenBlur.qml
        BigClock.qml
        ClockVeil.qml
        PillButton.qml
        Toggle.qml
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
    FILES shaders/tint.frag shaders/blur.frag shaders/still.frag
)

target_include_directories(espresso_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(espresso_ui PUBLIC Qt6::Quick Qt6::Svg espresso_system)
