# CMakeLists.txt for sccp-gt-inspector
#
# Targets
#   sccp_core          portable parsing, analysis, reports and model layer (static library)
#   sccp-gt-inspector  console CLI (all platforms)
#   test_runner        core tests (CTest name: core_tests)
#   test_model         portable model tests (CTest name: model_tests)
#   sccp-gt-win32      native Win32 GUI, Windows only (MSVC or MinGW-w64)
#
# CMake / CTest builds the CLI and portable tests on supported host platforms.
# On Windows it can also build sccp-gt-win32.exe when SCCP_BUILD_WIN32_GUI is ON.
# The optional 127.0.0.1 web GUI and its request-layer tests are Makefile-only
# targets (make gui and make gui-test); they are not CMake targets.

cmake_minimum_required(VERSION 3.16)

project(sccp-gt-inspector VERSION 1.0.1 LANGUAGES CXX)

if(WIN32)
  enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SCCP_BUILD_CLI "Build the console CLI" ON)
option(SCCP_BUILD_TESTS "Build the unit tests" ON)
option(SCCP_BUILD_WIN32_GUI "Build the native Win32 GUI (Windows only)" ON)

# Portable core, shared by the CLI, the tests and the Win32 GUI.
add_library(sccp_core STATIC
  src/gt_inspector.cpp
  src/gt_analysis.cpp
  src/gt_export.cpp
  src/cli.cpp
  src/gt_model.cpp)
target_include_directories(sccp_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

function(sccp_enable_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()

sccp_enable_warnings(sccp_core)

if(SCCP_BUILD_CLI)
  add_executable(sccp-gt-inspector src/main.cpp)
  target_link_libraries(sccp-gt-inspector PRIVATE sccp_core)
  sccp_enable_warnings(sccp-gt-inspector)
  if(MINGW)
    target_link_options(sccp-gt-inspector PRIVATE -static -static-libgcc -static-libstdc++)
  endif()
endif()

if(SCCP_BUILD_TESTS)
  enable_testing()

  add_executable(test_runner tests/test_runner.cpp)
  target_link_libraries(test_runner PRIVATE sccp_core)
  sccp_enable_warnings(test_runner)
  add_test(NAME core_tests COMMAND test_runner)

  add_executable(test_model tests/test_model.cpp)
  target_link_libraries(test_model PRIVATE sccp_core)
  sccp_enable_warnings(test_model)
  add_test(NAME model_tests COMMAND test_model)
endif()

if(WIN32 AND SCCP_BUILD_WIN32_GUI)
  # WIN32 selects the GUI subsystem: no console window. CMake adds -mwindows for
  # MinGW and /SUBSYSTEM:WINDOWS for MSVC.
  add_executable(sccp-gt-win32 WIN32
    src/win32/win32_main.cpp
    src/win32/win32_text.cpp
    src/win32/win32_text.hpp
    src/win32/win32_common.hpp
    src/win32/sccp-gt-win32.rc
    src/win32/sccp-gt-win32.manifest)
  target_include_directories(sccp-gt-win32 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/win32)
  target_compile_definitions(sccp-gt-win32 PRIVATE UNICODE _UNICODE)
  target_link_libraries(sccp-gt-win32 PRIVATE sccp_core comctl32 comdlg32 gdi32 user32 kernel32)
  sccp_enable_warnings(sccp-gt-win32)

  if(MINGW)
    # -municode selects the wWinMain entry point. The static flags keep the
    # executable free of MinGW runtime DLLs, so it runs on a clean Windows machine.
    target_link_options(sccp-gt-win32 PRIVATE -municode -static -static-libgcc -static-libstdc++)
  endif()
endif()
