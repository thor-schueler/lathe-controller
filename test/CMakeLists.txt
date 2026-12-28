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

# build_number.py writes this file for the firmware. The tests do not depend on what is in it.
file(CONFIGURE OUTPUT generated/version_build.h CONTENT "#pragma once
#define FW_GIT_BUILD_NUMBER 7
#define FW_GIT_BUILD_COMMIT \"abc1234\"
")

set(TEST_SOURCES
  ${FIRMWARE_DIR}/main.cpp
  ${FIRMWARE_DIR}/version.cpp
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
find_package(Threads REQUIRED)

function(add_firmware_tests name)
  add_executable(${name} ${TEST_SOURCES})
  target_include_directories(${name} PRIVATE fakes ${CMAKE_BINARY_DIR}/doctest ${CMAKE_BINARY_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR} ${FIRMWARE_DIR})
  target_link_libraries(${name} PRIVATE Threads::Threads)
  if(MSVC)
    target_compile_options(${name} PRIVATE /utf-8)
  elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(${name} PRIVATE -Wno-volatile)
  endif()
endfunction()

add_firmware_tests(firmware_tests)

# The firmware can also use an interrupt to measure the RPM. That is not what is flashed, but keep it working.
add_firmware_tests(firmware_tests_rpm_interrupt)
target_compile_definitions(firmware_tests_rpm_interrupt PRIVATE USE_POLLING_FOR_RPM=false)

# One entry per suite, so they can run at the same time
enable_testing()
foreach(suite "start and stop" "direction relays" "emergency stop" "rpm" "display" "logger")
  add_test(NAME ${suite} COMMAND firmware_tests --test-suite=${suite})
  set_tests_properties(${suite} PROPERTIES
    TIMEOUT 300
    FAIL_REGULAR_EXPRESSION "test cases: +0 ")   # the suite was renamed
endforeach()
add_test(NAME "rpm with interrupt" COMMAND firmware_tests_rpm_interrupt --test-suite=rpm)
set_tests_properties("rpm with interrupt" PROPERTIES
  TIMEOUT 300
  FAIL_REGULAR_EXPRESSION "test cases: +0 ")

# The two scripts for the version numbers
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME "version scripts" COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_version_scripts.py)
set_tests_properties("version scripts" PROPERTIES TIMEOUT 120)
