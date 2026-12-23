# Charge manager (ADR 0004): a pure C++ decision core, shared by the
# espresso-charged daemon and the initramfs charger program. No Qt.
cmake_minimum_required(VERSION 3.20)
project(espresso-charge LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -Wpedantic)

add_library(charge_core STATIC core/charge_core.cpp)
target_include_directories(charge_core PUBLIC core)

# The daemon only builds for Linux (I2C, GPIO and netlink uAPI headers).
add_executable(espresso-charged daemon/main.cpp daemon/hw.cpp)
target_link_libraries(espresso-charged PRIVATE charge_core)
install(TARGETS espresso-charged RUNTIME DESTINATION bin)

include(CTest)
if(BUILD_TESTING)
    add_executable(test_charge_core tests/test_core.cpp)
    target_link_libraries(test_charge_core PRIVATE charge_core)
    add_test(NAME charge_core COMMAND test_charge_core)
endif()
