cmake_minimum_required(VERSION 3.16)
project(zero-flasher VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

option(ZEROFLASHER_BUILD_TESTS "Build Zero Flasher core unit tests" ON)

add_library(zero_flasher_core STATIC
    src/model/I18n.cpp
    src/model/SerialPortModel.cpp
    src/model/FirmwareModel.cpp
    src/model/CatalogJson.cpp
    src/model/EsptoolRunner.cpp
)

target_include_directories(zero_flasher_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(zero_flasher_core PUBLIC
    Threads::Threads
)

target_compile_options(zero_flasher_core PRIVATE
    -Wall -Wextra -Wpedantic
)

if(ZEROFLASHER_BUILD_TESTS)
    enable_testing()
    add_executable(zero_flasher_core_tests
        tests/test_flasher_core.cpp
    )
    target_link_libraries(zero_flasher_core_tests PRIVATE zero_flasher_core)
    add_test(NAME zero_flasher_core_tests COMMAND zero_flasher_core_tests)
endif()
