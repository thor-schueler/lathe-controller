# Runs the real firmware code on a PC against a simulated lathe. See README.md.
cmake_minimum_required(VERSION 3.25)
project(lathe_controller_tests CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# doctest is a single header. It is downloaded once into the build folder.
set(DOCTEST_VERSION 2.5.3)
set(DOCTEST_HEADER ${CMAKE_BINARY_DIR}/doctest/doctest.h)
file(DOWNLOAD
  https://raw.githubusercontent.com/doctest/doctest/v${DOCTEST_VERSION}/doctest/doctest.h
  ${DOCTEST_HEADER}
  EXPECTED_HASH SHA256=cfd518a3ef90f67e1f3ba514df23fb3627437de1a2feeba78cf5062a40021421
  TLS_VERIFY ON)

# All of the firmware is built, exactly as it is flashed. Only the Arduino and ESP32 headers are replaced.
set(FIRMWARE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)
file(GLOB_RECURSE FIRMWARE_SOURCES CONFIGURE_DEPENDS ${FIRMWARE_DIR}/src/*.cpp)

add_executable(firmware_tests
  ${FIRMWARE_DIR}/main.cpp
  ${FIRMWARE_SOURCES}
  fakes/fakes.cpp
  fakes/spi_panel.cpp
  support/simulator.cpp
  support/lathe.cpp
  tests/doctest_main.cpp
  tests/test_start_stop.cpp
  tests/test_direction_relays.cpp
  tests/test_emergency_stop.cpp
  tests/test_rpm.cpp
  tests/test_display.cpp
  tests/test_logger.cpp)
target_include_directories(firmware_tests PRIVATE fakes ${CMAKE_BINARY_DIR}/doctest ${CMAKE_CURRENT_SOURCE_DIR} ${FIRMWARE_DIR})

find_package(Threads REQUIRED)
target_link_libraries(firmware_tests PRIVATE Threads::Threads)

if(MSVC)
  target_compile_options(firmware_tests PRIVATE /utf-8)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  target_compile_options(firmware_tests PRIVATE -Wno-volatile)
endif()

# One entry per suite, so they can run at the same time
enable_testing()
foreach(suite "start and stop" "direction relays" "emergency stop" "rpm" "display" "logger")
  add_test(NAME ${suite} COMMAND firmware_tests --test-suite=${suite})
  set_tests_properties(${suite} PROPERTIES
    TIMEOUT 300
    FAIL_REGULAR_EXPRESSION "test cases: +0 ")   # the suite was renamed
endforeach()
