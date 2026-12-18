# Qt 6 Quick spike for espresso-clock (roadmap Stage 4.0).
# Goal: measure animation fps, RAM, idle CPU and power on the SGX540 before
# committing to Qt. Throwaway code; the real app lives in app/ (Stage 4.1).
cmake_minimum_required(VERSION 3.21)
project(espresso-clock-spike VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Quick)
qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(espresso-clock-spike
    main.cpp
    framestats.cpp framestats.h
)

# Bundles Main.qml into the binary, compiles it ahead of time (qmlcachegen)
# and exposes the C++ types marked QML_ELEMENT under the "Spike" module.
qt_add_qml_module(espresso-clock-spike
    URI Spike
    VERSION 1.0
    QML_FILES Main.qml
)

target_link_libraries(espresso-clock-spike PRIVATE Qt6::Quick)

install(TARGETS espresso-clock-spike RUNTIME DESTINATION bin)
