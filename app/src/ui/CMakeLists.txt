# EspressoClock.Ui: the design system (colors, type, spacing) and reusable
# components. QML only; it uses EspressoClock.System for live data.
qt_add_library(espresso_ui STATIC)

set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(espresso_ui
    URI EspressoClock.Ui
    VERSION 1.0
    IMPORTS EspressoClock.System
    QML_FILES
        Theme.qml
        Card.qml
        TabBar.qml
        StatusBar.qml
)

target_link_libraries(espresso_ui PRIVATE espresso_system)
