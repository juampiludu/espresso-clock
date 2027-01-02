# espresso-clock: the clock app (Qt 6 Quick). See notes/decisions/0003 (private)
# and the README for the architecture.
cmake_minimum_required(VERSION 3.21)
project(espresso-clock VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Gui Quick Svg ShaderTools DBus Network Concurrent HttpServer)
qt_standard_project_setup(REQUIRES 6.5)

# Every QML module is written to one import path in the build tree, laid out by
# URI (EspressoClock/Ui, EspressoClock/System, ...). qmllint and the QML
# language server resolve imports from there.
set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml)

add_subdirectory(src/imaging) # Image work without QML, shared with espresso-photos
add_subdirectory(src/agenda)  # The calendar's events, shared with espresso-photos
add_subdirectory(src/system)  # EspressoClock.System: C++ backends
add_subdirectory(src/ui)      # EspressoClock.Ui: theme and reusable components
add_subdirectory(src/app)     # EspressoClock: window and pages, plus the executable
add_subdirectory(src/photos)  # espresso-photos: receives and stores the photos

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
